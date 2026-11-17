#pragma once

// glTF 2.0 / GLB 加载器：把 glTF 的网格 + PBR 材质转成本项目的 Mesh + 五张贴图。
//
// 支持范围（够看模型，不做完整实现）：
//   - .glb（二进制容器）和 .gltf（JSON + 外部 / 内嵌 buffer）
//   - 几何：POSITION / NORMAL / TEXCOORD_0，索引或非索引，常见 componentType
//   - 节点层级：递归烘焙成世界矩阵，再乘到顶点上。本项目的 Model 只有一个
//     TransformParameters，表达不了模型内部的节点树，所以整棵树摊平成一份网格。
//   - 材质：pbrMetallicRoughness 的 baseColor / metallicRoughness / normal / occlusion，
//     以及 baseColorFactor、roughnessFactor、metallicFactor 这些常数项
//   - 多材质：glTF 里每个 primitive 可以有自己的材质，这里按材质拆成多个 Part，
//     每个 Part 单独出一份网格 + 五张贴图。调用方（AsyncModelLoader）会把它们
//     建成同一场景里的多个 Model，这样房间、机械这类多材质模型才不会张冠李戴。
//
// 明确不支持（跳过而不是报错）：
//   - 动画、蒙皮、morph target、稀疏 accessor
//   - KTX2 / DDS 压缩贴图（只认 PNG / JPEG，走 stb_image）

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "Json.h"
#include "LoadProgress.h"
#include "Mesh.h"
#include "PathUtil.h"
#include "Vec3.h"
#include "../vendored/stb_image/stb_image.h"

namespace Gltf
{
	// 解码后的贴图：行优先、v=0 在底部（交给 texture::LoadFromRgba）
	struct Image
	{
		std::vector<unsigned char> rgba;
		int width = 0;
		int height = 0;

		bool Valid() const { return !rgba.empty() && width > 0 && height > 0; }
	};

	struct Result
	{
		// 一个材质对应一份网格 + 五张贴图。单材质的模型只有一个 Part。
		struct Part
		{
			Mesh mesh;
			Image albedo, normal, rough, metal, ao;
			std::string materialName;
		};

		std::vector<Part> parts;

		size_t TotalVertices() const
		{
			size_t n = 0;
			for (const Part& p : parts) n += p.mesh.vertices.size();
			return n;
		}

		size_t TotalFaces() const
		{
			size_t n = 0;
			for (const Part& p : parts) n += p.mesh.Faces.size();
			return n;
		}
	};

	// ---------------- 二进制读取 ----------------

	inline uint32_t ReadU32(const unsigned char* p)
	{
		return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
	}

	inline uint16_t ReadU16(const unsigned char* p)
	{
		return (uint16_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8));
	}

	inline int ComponentSize(int componentType)
	{
		switch (componentType)
		{
		case 5120: return 1;   // BYTE
		case 5121: return 1;   // UNSIGNED_BYTE
		case 5122: return 2;   // SHORT
		case 5123: return 2;   // UNSIGNED_SHORT
		case 5125: return 4;   // UNSIGNED_INT
		case 5126: return 4;   // FLOAT
		default:   return 0;
		}
	}

	inline int TypeComponents(const std::string& type)
	{
		if (type == "SCALAR") return 1;
		if (type == "VEC2")   return 2;
		if (type == "VEC3")   return 3;
		if (type == "VEC4")   return 4;
		return 0;
	}

	// 读一个分量并归一化。normalized 只对整数类型有意义。
	inline float ReadComponent(const unsigned char* p, int componentType, bool normalized)
	{
		switch (componentType)
		{
		case 5120:
		{
			const int8_t v = (int8_t)p[0];
			return normalized ? std::max(-1.0f, (float)v / 127.0f) : (float)v;
		}
		case 5121:
			return normalized ? (float)p[0] / 255.0f : (float)p[0];
		case 5122:
		{
			const int16_t v = (int16_t)ReadU16(p);
			return normalized ? std::max(-1.0f, (float)v / 32767.0f) : (float)v;
		}
		case 5123:
		{
			const uint16_t v = ReadU16(p);
			return normalized ? (float)v / 65535.0f : (float)v;
		}
		case 5125:
		{
			const uint32_t v = ReadU32(p);
			return normalized ? (float)v / 4294967295.0f : (float)v;
		}
		case 5126:
		{
			float f = 0.0f;
			std::memcpy(&f, p, 4);
			return f;
		}
		default: return 0.0f;
		}
	}

	// ---------------- 文档 ----------------

	struct Document
	{
		Json::Value root;
		std::vector<std::vector<unsigned char>> buffers;   // buffers[i] 的完整内容
		std::string baseDir;                               // 外部资源的相对目录
	};

	// data: URI 解码（glTF 内嵌 buffer / 贴图常用 base64）
	inline bool DecodeDataUri(const std::string& uri, std::vector<unsigned char>& out)
	{
		out.clear();
		if (uri.size() < 6 || uri.compare(0, 5, "data:") != 0) return false;

		const size_t comma = uri.find(',');
		if (comma == std::string::npos) return false;

		const bool isBase64 = uri.find(";base64", 5) != std::string::npos &&
			uri.find(";base64", 5) < comma;

		if (!isBase64)
		{
			out.assign(uri.begin() + (long)comma + 1, uri.end());
			return true;
		}

		auto decode = [](char c) -> int
		{
			if (c >= 'A' && c <= 'Z') return c - 'A';
			if (c >= 'a' && c <= 'z') return c - 'a' + 26;
			if (c >= '0' && c <= '9') return c - '0' + 52;
			if (c == '+') return 62;
			if (c == '/') return 63;
			return -1;
		};

		out.reserve((uri.size() - comma) * 3 / 4 + 4);

		unsigned int acc = 0;
		int bits = 0;
		for (size_t i = comma + 1; i < uri.size(); ++i)
		{
			const int v = decode(uri[i]);
			if (v < 0) continue;   // 跳过 '=' 和换行

			acc = (acc << 6) | (unsigned int)v;
			bits += 6;
			if (bits >= 8)
			{
				bits -= 8;
				out.push_back((unsigned char)((acc >> bits) & 0xFF));
			}
		}
		return true;
	}

	// ---------------- accessor 读取 ----------------

	struct AccessorReader
	{
		int componentType = 5126;
		bool normalized = false;
		int components = 0;
		size_t count = 0;
		size_t stride = 0;
		const unsigned char* base = nullptr;

		// 失败一律返回 false，调用方按"这个属性没有"处理
		bool Init(const Document& doc, const Json::Value* acc)
		{
			if (!acc || !acc->IsObject()) return false;

			componentType = acc->IntAt("componentType", 5126);
			const Json::Value* norm = acc->Find("normalized");
			normalized = norm && norm->boolean;
			components = TypeComponents(acc->StringAt("type"));
			count = (size_t)acc->IntAt("count", 0);

			if (components <= 0 || count == 0) return false;

			const int csize = ComponentSize(componentType);
			if (csize <= 0) return false;

			// 稀疏 accessor 的数据分"基础部分 + 覆盖项"，只读基础部分会得到一份
			// 静默错误的模型，不如直接拒绝
			if (acc->Find("sparse")) return false;

			const int viewIndex = acc->IntAt("bufferView", -1);
			if (viewIndex < 0) return false;

			const Json::Value* views = doc.root.Find("bufferViews");
			const Json::Value* view = views ? views->At((size_t)viewIndex) : nullptr;
			if (!view) return false;

			const int bufferIndex = view->IntAt("buffer", -1);
			if (bufferIndex < 0 || (size_t)bufferIndex >= doc.buffers.size()) return false;

			const std::vector<unsigned char>& buf = doc.buffers[(size_t)bufferIndex];

			const size_t viewOffset = (size_t)view->NumberAt("byteOffset", 0);
			const size_t viewLength = (size_t)view->NumberAt("byteLength", 0);
			const size_t accOffset = (size_t)acc->NumberAt("byteOffset", 0);

			const size_t packSize = (size_t)components * (size_t)csize;
			stride = (size_t)view->NumberAt("byteStride", 0);
			if (stride == 0) stride = packSize;   // 没写就是紧密排列
			if (stride < packSize) return false;

			const size_t begin = viewOffset + accOffset;
			if (begin > buf.size()) return false;
			if (viewLength > 0 && begin + viewLength > buf.size()) return false;
			if (count > 1 && begin + (count - 1) * stride + packSize > buf.size()) return false;

			base = buf.data() + begin;
			return true;
		}

		// 读第 i 个元素，返回实际写入的分量数
		int Read(size_t i, float out[4]) const
		{
			if (!base || i >= count) return 0;

			const unsigned char* p = base + i * stride;
			const int n = std::min(components, 4);
			const int csize = ComponentSize(componentType);

			for (int c = 0; c < n; ++c)
				out[c] = ReadComponent(p + (size_t)c * (size_t)csize, componentType, normalized);

			return n;
		}

		uint32_t ReadIndex(size_t i) const
		{
			if (!base || i >= count) return 0;

			const unsigned char* p = base + i * stride;
			switch (componentType)
			{
			case 5121: return (uint32_t)p[0];
			case 5123: return (uint32_t)ReadU16(p);
			case 5125: return ReadU32(p);
			case 5126:
			{
				// 非标准但存在：有的导出器把索引写成 float
				float f = 0.0f;
				std::memcpy(&f, p, 4);
				return (uint32_t)(f < 0.0f ? 0.0f : f);
			}
			default: return 0;
			}
		}
	};

	// ---------------- 节点变换 ----------------

	// 4×4 列主序（glTF 约定）
	struct Mat4
	{
		float m[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };

		Vec3 TransformPoint(const Vec3& v) const
		{
			return Vec3(
				m[0] * v.x + m[4] * v.y + m[8]  * v.z + m[12],
				m[1] * v.x + m[5] * v.y + m[9]  * v.z + m[13],
				m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14]);
		}

		Vec3 TransformDirection(const Vec3& v) const
		{
			return Vec3(
				m[0] * v.x + m[4] * v.y + m[8]  * v.z,
				m[1] * v.x + m[5] * v.y + m[9]  * v.z,
				m[2] * v.x + m[6] * v.y + m[10] * v.z);
		}

		// this * o：先应用 o，再应用 this
		Mat4 operator*(const Mat4& o) const
		{
			Mat4 r;
			for (int row = 0; row < 4; ++row)
			{
				for (int col = 0; col < 4; ++col)
				{
					float sum = 0.0f;
					for (int k = 0; k < 4; ++k)
						sum += m[k * 4 + row] * o.m[col * 4 + k];
					r.m[col * 4 + row] = sum;
				}
			}
			return r;
		}

		// 行列式只看左上 3×3；为负说明这个变换带镜像，三角形绕序被翻转了
		float Determinant3() const
		{
			return m[0] * (m[5] * m[10] - m[9] * m[6])
			     - m[4] * (m[1] * m[10] - m[9] * m[2])
			     + m[8] * (m[1] * m[6]  - m[5] * m[2]);
		}
	};

	inline Mat4 ReadNodeMatrix(const Json::Value& node)
	{
		if (const Json::Value* mat = node.Find("matrix"))
		{
			if (mat->IsArray() && mat->Size() >= 16)
			{
				Mat4 out;
				for (size_t i = 0; i < 16; ++i)
				{
					const Json::Value* v = mat->At(i);
					out.m[i] = v ? (float)v->NumberOr(0.0) : 0.0f;
				}
				return out;
			}
		}

		const auto readFloats = [&node](const char* key, float* dst, size_t n, float fallback)
		{
			const Json::Value* v = node.Find(key);
			if (!v || !v->IsArray() || v->Size() < n) return false;

			for (size_t i = 0; i < n; ++i)
			{
				const Json::Value* item = v->At(i);
				dst[i] = item ? (float)item->NumberOr(fallback) : fallback;
			}
			return true;
		};

		float t[3] = { 0, 0, 0 };
		float r[4] = { 0, 0, 0, 1 };
		float s[3] = { 1, 1, 1 };

		readFloats("translation", t, 3, 0.0f);
		readFloats("rotation", r, 4, 0.0f);
		readFloats("scale", s, 3, 1.0f);

		const float qx = r[0], qy = r[1], qz = r[2], qw = r[3];
		const float xx = qx * qx, yy = qy * qy, zz = qz * qz;
		const float xy = qx * qy, xz = qx * qz, yz = qy * qz;
		const float wx = qw * qx, wy = qw * qy, wz = qw * qz;

		Mat4 out;
		out.m[0]  = (1.0f - 2.0f * (yy + zz)) * s[0];
		out.m[1]  = (2.0f * (xy + wz)) * s[0];
		out.m[2]  = (2.0f * (xz - wy)) * s[0];
		out.m[3]  = 0.0f;

		out.m[4]  = (2.0f * (xy - wz)) * s[1];
		out.m[5]  = (1.0f - 2.0f * (xx + zz)) * s[1];
		out.m[6]  = (2.0f * (yz + wx)) * s[1];
		out.m[7]  = 0.0f;

		out.m[8]  = (2.0f * (xz + wy)) * s[2];
		out.m[9]  = (2.0f * (yz - wx)) * s[2];
		out.m[10] = (1.0f - 2.0f * (xx + yy)) * s[2];
		out.m[11] = 0.0f;

		out.m[12] = t[0];
		out.m[13] = t[1];
		out.m[14] = t[2];
		out.m[15] = 1.0f;
		return out;
	}

	// ---------------- 贴图工具 ----------------

	// glTF 的 UV 原点在左上，本项目贴图约定 v=0 在底部，所以要上下翻转
	inline bool DecodeImage(const std::vector<unsigned char>& bytes, Image& out)
	{
		out.rgba.clear();
		out.width = out.height = 0;

		if (bytes.empty()) return false;

		stbi_set_flip_vertically_on_load(true);

		int w = 0, h = 0, ch = 0;
		unsigned char* data = stbi_load_from_memory(bytes.data(), (int)bytes.size(), &w, &h, &ch, 4);
		if (!data) return false;

		out.width = w;
		out.height = h;
		out.rgba.assign(data, data + (size_t)w * h * 4);
		stbi_image_free(data);
		return true;
	}

	// 抽出某个通道做成灰度图。ORM 打包（AO=R / roughness=G / metallic=B）靠它拆。
	inline bool ExtractChannel(const Image& src, int channel, Image& out)
	{
		if (!src.Valid() || channel < 0 || channel > 3) return false;

		out.width = src.width;
		out.height = src.height;
		out.rgba.resize(src.rgba.size());

		const size_t pixels = (size_t)src.width * (size_t)src.height;
		for (size_t i = 0; i < pixels; ++i)
		{
			const unsigned char v = src.rgba[i * 4 + (size_t)channel];
			out.rgba[i * 4 + 0] = v;
			out.rgba[i * 4 + 1] = v;
			out.rgba[i * 4 + 2] = v;
			out.rgba[i * 4 + 3] = 255;
		}
		return true;
	}

	// 1×1 常数贴图（材质只给了 factor 没给图时用）
	inline void SolidImage(unsigned char r, unsigned char g, unsigned char b, Image& out)
	{
		out.width = out.height = 1;
		out.rgba.assign({ r, g, b, 255 });
	}

	// ---------------- 加载器 ----------------

	class Loader
	{
	public:
		bool Load(const std::string& path, Result& out, std::string& error)
		{
			mError.clear();
			mResult = &out;

			std::vector<unsigned char> fileBytes;
			if (!PathUtil::ReadFile(path, fileBytes))
			{
				error = "无法读取文件：" + path;
				return false;
			}

			if (!ParseContainer(fileBytes, path))
			{
				error = mError.empty() ? "glTF 解析失败" : mError;
				return false;
			}

			if (!BuildMeshes())
			{
				error = mError.empty() ? "glTF 网格构建失败" : mError;
				return false;
			}

			BuildMaterials();
			error.clear();
			return true;
		}

	private:
		Document mDoc;
		Result* mResult = nullptr;
		std::string mError;

		int mFirstMaterial = -1;
		std::map<int, Image> mImageCache;
		std::map<int, int> mPartByMaterial;   // 材质下标 → parts 下标（-1 = 无材质）

		bool Fail(const std::string& reason)
		{
			if (mError.empty()) mError = reason;
			return false;
		}

		// ---- 容器：GLB（"glTF" 魔数）或纯 JSON 的 .gltf ----

		bool ParseContainer(const std::vector<unsigned char>& bytes, const std::string& path)
		{
			if (bytes.size() < 12) return Fail("文件太小，不是有效的 glTF 2.0");

			const bool isGlb = bytes[0] == 'g' && bytes[1] == 'l' && bytes[2] == 'T' && bytes[3] == 'F';

			const char* jsonBegin = nullptr;
			const char* jsonEnd = nullptr;
			std::vector<unsigned char> binChunk;

			if (isGlb)
			{
				const uint32_t version = ReadU32(bytes.data() + 4);
				if (version != 2)
					return Fail("只支持 glTF 2.0 的 GLB（文件版本 " + std::to_string(version) + "）");

				size_t offset = 12;
				while (offset + 8 <= bytes.size())
				{
					const uint32_t chunkLength = ReadU32(bytes.data() + offset);
					const uint32_t chunkType = ReadU32(bytes.data() + offset + 4);
					offset += 8;

					// 长度越界：能读多少读多少，不直接失败（有些导出器末尾少写填充）
					const size_t available = bytes.size() - offset;
					const size_t take = std::min((size_t)chunkLength, available);

					if (chunkType == 0x4E4F534A)        // "JSON"
					{
						jsonBegin = (const char*)bytes.data() + offset;
						jsonEnd = jsonBegin + take;
					}
					else if (chunkType == 0x004E4942)   // "BIN\0"
					{
						binChunk.assign(bytes.begin() + (long)offset, bytes.begin() + (long)(offset + take));
					}

					offset += chunkLength;
				}

				if (!jsonBegin) return Fail("GLB 里没有 JSON chunk");
			}
			else
			{
				jsonBegin = (const char*)bytes.data();
				jsonEnd = jsonBegin + bytes.size();
			}

			std::string jsonError;
			Json::Parser parser;
			if (!parser.Parse(jsonBegin, jsonEnd, mDoc.root, jsonError))
				return Fail(jsonError.empty() ? "JSON 解析失败" : jsonError);

			if (const Json::Value* asset = mDoc.root.Find("asset"))
			{
				const std::string version = asset->StringAt("version");
				if (!version.empty() && version.compare(0, 1, "2") != 0)
					return Fail("只支持 glTF 2.x（文件声明的是 " + version + "）");
			}

			const std::filesystem::path p = PathUtil::FromUtf8(path);
			mDoc.baseDir = PathUtil::ToUtf8(p.parent_path());

			const Json::Value* buffers = mDoc.root.Find("buffers");
			mDoc.buffers.resize(buffers ? buffers->Size() : 0);

			return LoadBuffers(binChunk);
		}

		bool LoadBuffers(const std::vector<unsigned char>& binChunk)
		{
			const Json::Value* buffers = mDoc.root.Find("buffers");
			if (!buffers) return true;

			for (size_t i = 0; i < buffers->Size(); ++i)
			{
				const Json::Value* buf = buffers->At(i);
				if (!buf) continue;

				const std::string uri = buf->StringAt("uri");
				const size_t byteLength = (size_t)buf->NumberAt("byteLength", 0);
				std::vector<unsigned char>& target = mDoc.buffers[i];

				if (uri.empty())
				{
					// 没 uri 的就是 GLB 的 BIN chunk（只可能是第 0 个）
					if (i == 0 && !binChunk.empty()) target = binChunk;
					else target.assign(byteLength, 0);
					continue;
				}

				if (uri.compare(0, 5, "data:") == 0)
				{
					if (!DecodeDataUri(uri, target))
						return Fail("内嵌 buffer 的 data URI 解码失败");
					continue;
				}

				if (!PathUtil::ReadFile(JoinPath(mDoc.baseDir, uri), target))
					return Fail("找不到外部 buffer：" + uri);
			}
			return true;
		}

		// uri 可能是相对路径，也可能带 %20 这种百分号编码
		static std::string JoinPath(const std::string& dir, const std::string& name)
		{
			if (dir.empty()) return name;
			if (name.empty()) return dir;

			std::string decoded;
			decoded.reserve(name.size());

			const auto hex = [](char c) -> int
			{
				if (c >= '0' && c <= '9') return c - '0';
				if (c >= 'a' && c <= 'f') return c - 'a' + 10;
				if (c >= 'A' && c <= 'F') return c - 'A' + 10;
				return -1;
			};

			for (size_t i = 0; i < name.size(); ++i)
			{
				if (name[i] == '%' && i + 2 < name.size())
				{
					const int hi = hex(name[i + 1]);
					const int lo = hex(name[i + 2]);
					if (hi >= 0 && lo >= 0)
					{
						decoded += (char)(hi * 16 + lo);
						i += 2;
						continue;
					}
				}
				decoded += name[i];
			}

			const char last = dir.back();
			if (last == '/' || last == '\\') return dir + decoded;
			return dir + "/" + decoded;
		}

		const Json::Value* AccessorAt(int index) const
		{
			if (index < 0) return nullptr;
			const Json::Value* accessors = mDoc.root.Find("accessors");
			return accessors ? accessors->At((size_t)index) : nullptr;
		}

		// ---- 网格 ----

		bool BuildMeshes()
		{
			const Json::Value* nodes = mDoc.root.Find("nodes");
			if (!nodes) return Fail("glTF 里没有 nodes");

			std::vector<int> roots;

			const Json::Value* scenes = mDoc.root.Find("scenes");
			const Json::Value* scene = scenes ? scenes->At((size_t)std::max(0, mDoc.root.IntAt("scene", 0))) : nullptr;

			if (scene)
			{
				if (const Json::Value* list = scene->Find("nodes"))
					for (size_t i = 0; i < list->Size(); ++i)
						if (const Json::Value* v = list->At(i))
							roots.push_back((int)v->NumberOr(-1.0));
			}

			// 没有 scene 描述：把所有"不是别人子节点"的节点当根
			if (roots.empty())
			{
				std::vector<bool> isChild(nodes->Size(), false);
				for (size_t i = 0; i < nodes->Size(); ++i)
				{
					const Json::Value* node = nodes->At(i);
					if (!node) continue;

					if (const Json::Value* children = node->Find("children"))
						for (size_t c = 0; c < children->Size(); ++c)
							if (const Json::Value* v = children->At(c))
							{
								const int idx = (int)v->NumberOr(-1.0);
								if (idx >= 0 && idx < (int)isChild.size()) isChild[(size_t)idx] = true;
							}
				}

				for (size_t i = 0; i < isChild.size(); ++i)
					if (!isChild[i]) roots.push_back((int)i);
			}

			std::vector<bool> visited(nodes->Size(), false);
			for (int root : roots)
				WalkNode(root, Mat4(), visited);

			if (mResult->parts.empty() || mResult->TotalVertices() == 0)
				return Fail("glTF 里没有可用的三角形几何");
			return true;
		}

		void WalkNode(int index, const Mat4& parent, std::vector<bool>& visited)
		{
			const Json::Value* nodes = mDoc.root.Find("nodes");
			if (index < 0 || index >= (int)visited.size()) return;

			const Json::Value* node = nodes ? nodes->At((size_t)index) : nullptr;
			if (!node) return;

			if (visited[(size_t)index]) return;   // 畸形文件里的环
			visited[(size_t)index] = true;

			const Mat4 world = parent * ReadNodeMatrix(*node);

			const int meshIndex = node->IntAt("mesh", -1);
			if (meshIndex >= 0) AppendMesh(meshIndex, world);

			if (const Json::Value* children = node->Find("children"))
				for (size_t i = 0; i < children->Size(); ++i)
					if (const Json::Value* v = children->At(i))
						WalkNode((int)v->NumberOr(-1.0), world, visited);
		}

		// 按材质分配 Part 槽位：materialIndex → Result::parts 下标。
		// 同一材质复用同一个槽位，-1（无材质）单独占一个。
		int PartSlotFor(int materialIndex)
		{
			auto it = mPartByMaterial.find(materialIndex);
			if (it != mPartByMaterial.end()) return it->second;

			const int slot = (int)mResult->parts.size();
			mResult->parts.emplace_back();
			mResult->parts.back().materialName = materialIndex >= 0 ? MaterialName(materialIndex) : std::string();

			mPartByMaterial[materialIndex] = slot;
			return slot;
		}

		std::string MaterialName(int index) const
		{
			const Json::Value* materials = mDoc.root.Find("materials");
			const Json::Value* material = materials ? materials->At((size_t)index) : nullptr;
			return material ? material->StringAt("name") : std::string();
		}

		void AppendMesh(int meshIndex, const Mat4& world)
		{
			const Json::Value* meshes = mDoc.root.Find("meshes");
			const Json::Value* mesh = meshes ? meshes->At((size_t)meshIndex) : nullptr;
			if (!mesh) return;

			const Json::Value* primitives = mesh->Find("primitives");
			if (!primitives) return;

			// 镜像变换会翻转三角形绕序，背面剔除会把整个模型剔成透明
			const bool mirrored = world.Determinant3() < 0.0f;

			for (size_t pi = 0; pi < primitives->Size(); ++pi)
			{
				const Json::Value* prim = primitives->At(pi);
				if (!prim) continue;

				if (prim->IntAt("mode", 4) != 4) continue;   // 只要 TRIANGLES

				// 同一个材质的所有 primitive 并进同一个 Part；没有材质的单独一组
				const int materialIndex = prim->IntAt("material", -1);
				const int partSlot = PartSlotFor(materialIndex);

				const Json::Value* attrs = prim->Find("attributes");
				const Json::Value* posAttr = attrs ? attrs->Find("POSITION") : nullptr;
				if (!posAttr) continue;

				AccessorReader positions, normals, uvs, indices;

				if (!positions.Init(mDoc, AccessorAt((int)posAttr->NumberOr(-1.0)))) continue;
				if (positions.count == 0) continue;

				bool hasNormal = false;
				if (const Json::Value* a = attrs->Find("NORMAL"))
					hasNormal = normals.Init(mDoc, AccessorAt((int)a->NumberOr(-1.0)));

				bool hasUv = false;
				if (const Json::Value* a = attrs->Find("TEXCOORD_0"))
					hasUv = uvs.Init(mDoc, AccessorAt((int)a->NumberOr(-1.0)));

				bool hasIndex = false;
				if (const Json::Value* a = prim->Find("indices"))
					hasIndex = indices.Init(mDoc, AccessorAt((int)a->NumberOr(-1.0)));

				const size_t vertexCount = positions.count;
				const size_t triCount = hasIndex ? indices.count / 3 : vertexCount / 3;
				if (triCount == 0) continue;

				Mesh& target = mResult->parts[(size_t)partSlot].mesh;

				// 顶点并进同一份 Mesh，面索引整体加偏移。
				// 注意 vn / vt 用的是「每顶点一份」的写法：法线和 UV 都用同一个
				// baseVertex/baseUv 偏移，这样 Face 里三个索引一一对应。
				const int baseVertex = (int)target.vertices.size();
				const int baseUv = (int)target.Textures.size();

				target.vertices.reserve(target.vertices.size() + vertexCount);
				if (hasNormal) target.Normals.reserve(target.Normals.size() + vertexCount);
				if (hasUv) target.Textures.reserve(target.Textures.size() + vertexCount);

				for (size_t i = 0; i < vertexCount; ++i)
				{
					float v[4] = { 0, 0, 0, 0 };

					positions.Read(i, v);
					target.vertices.push_back(world.TransformPoint(Vec3(v[0], v[1], v[2])));

					// 法线只乘 3×3 部分再归一化：非等比缩放必须这么做
					if (hasNormal)
					{
						if (normals.Read(i, v) >= 3)
							target.Normals.push_back(world.TransformDirection(Vec3(v[0], v[1], v[2])).normalized());
						else
							target.Normals.push_back(Vec3(0, 1, 0));
					}

					// glTF 的 v 向上，本项目贴图 v=0 在底部，翻转
					if (hasUv)
					{
						if (uvs.Read(i, v) >= 2)
							target.Textures.push_back(Vec3(v[0], 1.0f - v[1], 0.0f));
						else
							target.Textures.push_back(Vec3(0, 0, 0));
					}
				}

				target.Faces.reserve(target.Faces.size() + triCount);

				for (size_t t = 0; t < triCount; ++t)
				{
					size_t src[3];
					if (hasIndex)
					{
						src[0] = indices.ReadIndex(t * 3 + 0);
						src[1] = indices.ReadIndex(t * 3 + 1);
						src[2] = indices.ReadIndex(t * 3 + 2);
					}
					else
					{
						src[0] = t * 3 + 0;
						src[1] = t * 3 + 1;
						src[2] = t * 3 + 2;
					}

					// 越界整面丢掉，绝不让它进 Mesh
					if (src[0] >= vertexCount || src[1] >= vertexCount || src[2] >= vertexCount) continue;

					// 镜像时交换后两个顶点，把绕序翻回来
					if (mirrored) std::swap(src[1], src[2]);

					Face face;
					for (int k = 0; k < 3; ++k)
					{
						const size_t local = src[k];
						face.v[k]  = baseVertex + (int)local;
						face.vn[k] = hasNormal ? (baseVertex + (int)local) : -1;
						face.vt[k] = hasUv ? (baseUv + (int)local) : -1;
					}

					target.Faces.push_back(face);
				}
			}
		}

		// ---- 材质 ----

		// texture 对象下标 → image 对象下标；找不到返回 -1
		int ImageIndexForTexture(int textureIndex) const
		{
			if (textureIndex < 0) return -1;

			const Json::Value* textures = mDoc.root.Find("textures");
			const Json::Value* texture = textures ? textures->At((size_t)textureIndex) : nullptr;
			if (!texture) return -1;

			// KHR_texture_basisu 之类走 extensions.source，这里只认 core 的 source
			const int source = texture->IntAt("source", -1);
			if (source < 0) return -1;

			const Json::Value* images = mDoc.root.Find("images");
			if (!images || (size_t)source >= images->Size()) return -1;
			return source;
		}

		static int TextureIndexOf(const Json::Value& owner, const char* key)
		{
			const Json::Value* info = owner.Find(key);
			return info ? info->IntAt("index", -1) : -1;
		}

		// 解码并缓存一张 image。同一张 ORM 图会被粗糙度/金属度/AO 三个槽位共用。
		bool LoadImage(int imageIndex, Image& out)
		{
			if (imageIndex < 0) return false;

			auto cached = mImageCache.find(imageIndex);
			if (cached != mImageCache.end())
			{
				out = cached->second;
				return out.Valid();
			}

			const Json::Value* images = mDoc.root.Find("images");
			const Json::Value* image = images ? images->At((size_t)imageIndex) : nullptr;
			if (!image) return false;

			std::vector<unsigned char> bytes;

			const std::string uri = image->StringAt("uri");

			if (!uri.empty())
			{
				if (uri.compare(0, 5, "data:") == 0)
				{
					if (!DecodeDataUri(uri, bytes)) return false;
				}
				else if (!PathUtil::ReadFile(JoinPath(mDoc.baseDir, uri), bytes))
				{
					return false;
				}
			}
			else
			{
				// GLB 里 image 走 bufferView
				const int viewIndex = image->IntAt("bufferView", -1);
				const Json::Value* views = mDoc.root.Find("bufferViews");
				const Json::Value* view = (viewIndex >= 0 && views) ? views->At((size_t)viewIndex) : nullptr;
				if (!view) return false;

				const int bufferIndex = view->IntAt("buffer", -1);
				if (bufferIndex < 0 || (size_t)bufferIndex >= mDoc.buffers.size()) return false;

				const std::vector<unsigned char>& buf = mDoc.buffers[(size_t)bufferIndex];
				const size_t offset = (size_t)view->NumberAt("byteOffset", 0);
				const size_t length = (size_t)view->NumberAt("byteLength", 0);

				if (offset > buf.size() || offset + length > buf.size()) return false;
				bytes.assign(buf.begin() + (long)offset, buf.begin() + (long)(offset + length));
			}

			Image decoded;
			if (!DecodeImage(bytes, decoded)) return false;

			LoadProgress::Add(bytes.size());
			mImageCache[imageIndex] = decoded;
			out = decoded;
			return true;
		}

		// 给每个 Part 填材质。多个 Part 之间共享 image 解码结果（ORM 图常被
		// 粗糙度/金属度/AO 三个槽位同时用到，缓存避免重复解码）。
		void BuildMaterials()
		{
			for (auto& kv : mPartByMaterial)
			{
				const int materialIndex = kv.first;
				const int slot = kv.second;
				if (slot < 0 || slot >= (int)mResult->parts.size()) continue;

				BuildOneMaterial(materialIndex, mResult->parts[(size_t)slot]);
			}
		}

		void BuildOneMaterial(int materialIndex, Result::Part& part)
		{
			const Json::Value* materials = mDoc.root.Find("materials");
			const Json::Value* material = (materialIndex >= 0 && materials)
				? materials->At((size_t)materialIndex) : nullptr;

			// 没材质：白模，粗糙度 / 金属度交给渲染器的默认值（0.5 / 0）
			if (!material) return;

			const Json::Value* pbr = material->Find("pbrMetallicRoughness");

			// ---- 基础色 ----
			if (pbr)
			{
				const int texIndex = TextureIndexOf(*pbr, "baseColorTexture");
				if (texIndex >= 0)
					LoadImage(ImageIndexForTexture(texIndex), part.albedo);

				// 没有贴图就用 baseColorFactor 当常数色。
				// glTF 的 factor 是线性的，而渲染器把 albedo 当 sRGB 解码，所以编码回 sRGB。
				if (!part.albedo.Valid())
				{
					if (const Json::Value* f = pbr->Find("baseColorFactor"))
					{
						if (f->IsArray() && f->Size() >= 3)
						{
							const auto toSrgb = [](double linear)
							{
								const double c = std::min(1.0, std::max(0.0, linear));
								const double s = (c <= 0.0031308) ? (c * 12.92)
									: (1.055 * std::pow(c, 1.0 / 2.4) - 0.055);
								return (unsigned char)std::min(255.0, std::max(0.0, s * 255.0 + 0.5));
							};

							SolidImage(toSrgb(f->At(0)->NumberOr(1.0)),
								toSrgb(f->At(1)->NumberOr(1.0)),
								toSrgb(f->At(2)->NumberOr(1.0)),
								part.albedo);
						}
					}
				}
			}

			// ---- 法线 ----
			const int normalTexIndex = TextureIndexOf(*material, "normalTexture");
			if (normalTexIndex >= 0)
				LoadImage(ImageIndexForTexture(normalTexIndex), part.normal);

			// ---- metallicRoughness：G = 粗糙度，B = 金属度（glTF 规范）----
			const int mrTexIndex = pbr ? TextureIndexOf(*pbr, "metallicRoughnessTexture") : -1;

			if (mrTexIndex >= 0)
			{
				Image packed;
				if (LoadImage(ImageIndexForTexture(mrTexIndex), packed))
				{
					ExtractChannel(packed, 1, part.rough);
					ExtractChannel(packed, 2, part.metal);
				}
			}
			else
			{
				const double rough = pbr ? pbr->NumberAt("roughnessFactor", 1.0) : 1.0;
				const double metal = pbr ? pbr->NumberAt("metallicFactor", 1.0) : 1.0;

				const auto byte = [](double v)
				{
					return (unsigned char)std::min(255.0, std::max(0.0, v * 255.0 + 0.5));
				};

				SolidImage(byte(rough), byte(rough), byte(rough), part.rough);
				SolidImage(byte(metal), byte(metal), byte(metal), part.metal);
			}

			// ---- occlusion：规范规定用 R 通道，通常和上面共用同一张 ORM 图 ----
			const int aoTexIndex = TextureIndexOf(*material, "occlusionTexture");
			if (aoTexIndex >= 0)
			{
				Image packed;
				if (LoadImage(ImageIndexForTexture(aoTexIndex), packed))
					ExtractChannel(packed, 0, part.ao);
			}
		}
	};
}
