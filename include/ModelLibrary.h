#pragma once

// 运行时模型库：扫描 scenes/ 下的 OBJ、按目录分组，并自动找出配套的 PBR 贴图。
//
// 目录约定（仓库里现存的三种布局都能认，新加的文件夹按任意一种放都能被扫到）：
//   scenes/<组>/meshes/<名>.obj + scenes/<组>/materials/<材质>/<材质>_albedo.png   statue / firehydrant
//   scenes/<组>/meshes/<名>.obj + scenes/<组>/materials/<名>_albedo.png           cerberus / chest
//   scenes/<组>/<名>.obj       + scenes/<组>/<名>_albedo.png                      随手摊平的
//
// 基础色认 _albedo / _diffuse / _basecolor / _base_color / _color 后缀，
// 其余四张按 _normal / _rough(_roughness) / _metal(_metallic) / _ao(_occlusion) 找。
// 找不到成套贴图时不报错，交给渲染器用白模 + 默认粗糙度兜底。

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

#include "PathUtil.h"

namespace ModelLibrary
{
	namespace fs = std::filesystem;

	// 一个模型配套的五张贴图路径；空字符串表示这张没有
	struct MaterialSet
	{
		std::string albedo, normal, rough, metal, ao;

		int Count() const
		{
			return (!albedo.empty()) + (!normal.empty()) + (!rough.empty()) + (!metal.empty()) + (!ao.empty());
		}

		bool Empty() const { return Count() == 0; }

		uint64_t Bytes() const
		{
			uint64_t total = 0;
			for (const std::string* path : { &albedo, &normal, &rough, &metal, &ao })
			{
				std::error_code ec;
				const auto size = fs::file_size(PathUtil::FromUtf8(*path), ec);
				if (!ec) total += static_cast<uint64_t>(size);
			}
			return total;
		}
	};

	// 列表里的一行
	struct Entry
	{
		std::string name;      // 显示名 / 场景名：优先组目录名，没有组就用文件名
		std::string group;     // 相对扫描根的第一级目录，可能为空
		std::string fileName;  // obj 文件名（列表里用来区分同一组下的多个网格）
		std::string objPath;   // 可直接交给 Model::Load / LoadGltf 的路径
		uint64_t objBytes = 0;
		bool gltf = false;     // 是不是 glb / gltf（材质自带，不走贴图命名约定）
		MaterialSet materials;
	};

	// ---------------- 小工具 ----------------

	inline std::string Lower(std::string s)
	{
		for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return s;
	}

	inline std::string Upper(std::string s)
	{
		for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		return s;
	}

	inline bool EndsWith(const std::string& s, const std::string& suffix)
	{
		return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
	}

	inline bool FileExists(const std::string& path)
	{
		std::error_code ec;
		return fs::is_regular_file(PathUtil::FromUtf8(path), ec) && !ec;
	}

	inline uint64_t FileSize(const std::string& path)
	{
		std::error_code ec;
		const auto size = fs::file_size(PathUtil::FromUtf8(path), ec);
		return ec ? 0 : static_cast<uint64_t>(size);
	}

	inline bool IsImageExt(const std::string& ext)
	{
		const std::string e = Lower(ext);
		return e == ".png" || e == ".jpg" || e == ".jpeg";
	}

	// 去掉扩展名
	inline std::string StripExt(const std::string& path)
	{
		const size_t dot = path.find_last_of('.');
		const size_t slash = path.find_last_of("/\\");
		if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return path;
		return path.substr(0, dot);
	}

	// “3.2 MB”这种人类可读的大小
	inline std::string SizeLabel(uint64_t bytes)
	{
		char buf[32];
		if (bytes >= (1ull << 30))      std::snprintf(buf, sizeof(buf), "%.2f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0));
		else if (bytes >= (1ull << 20)) std::snprintf(buf, sizeof(buf), "%.1f MB", (double)bytes / (1024.0 * 1024.0));
		else if (bytes >= 1024)         std::snprintf(buf, sizeof(buf), "%.0f KB", (double)bytes / 1024.0);
		else                            std::snprintf(buf, sizeof(buf), "%llu B", (unsigned long long)bytes);
		return buf;
	}

	// 在 prefix 后面依次试每个后缀 + 常见图片扩展名，命中就返回完整路径
	inline bool Probe(const std::string& prefix, std::initializer_list<const char*> suffixes, std::string& out)
	{
		static const char* const kExts[] = { ".png", ".jpg", ".jpeg", ".PNG", ".JPG", ".JPEG" };
		for (const char* suffix : suffixes)
		{
			for (const char* ext : kExts)
			{
				const std::string candidate = prefix + suffix + ext;
				if (FileExists(candidate))
				{
					out = candidate;
					return true;
				}
			}
		}
		return false;
	}

	// 基础色关键字。长的必须排在前面，否则 "_basecolor" 会先被 "_color" 截走。
	inline const char* const* AlbedoKeys()
	{
		static const char* const keys[] = { "_basecolor", "_base_color", "_albedo", "_diffuse", "_color" };
		return keys;
	}

	// 从一张图片的文件名里认出它是哪一类贴图
	inline bool LooksLikeNormalOrData(const std::string& stemLower)
	{
		return stemLower.find("normal") != std::string::npos ||
			stemLower.find("_nrm") != std::string::npos ||
			stemLower.find("rough") != std::string::npos ||
			stemLower.find("metal") != std::string::npos ||
			stemLower.find("_ao") != std::string::npos ||
			stemLower.find("occlusion") != std::string::npos ||
			stemLower.find("spec") != std::string::npos ||
			stemLower.find("height") != std::string::npos;
	}

	// "cerberus_mesh" → "cerberus"，用来和材质目录名对上
	inline std::string StripMeshSuffix(const std::string& stemLower)
	{
		static const char* const kSuffixes[] = { "_mesh", "-mesh", "_model", "-model", "_low", "-low" };
		for (const char* suffix : kSuffixes)
		{
			const std::string s(suffix);
			if (EndsWith(stemLower, s)) return stemLower.substr(0, stemLower.size() - s.size());
		}
		return stemLower;
	}

	// 给一个 obj 找配套贴图。找不到返回空集合（模型照样能加载，只是白模）。
	inline MaterialSet FindMaterials(const std::string& objPath)
	{
		MaterialSet result;

		const fs::path obj = PathUtil::FromUtf8(objPath);
		const fs::path objDir = obj.parent_path();
		if (objDir.empty()) return result;

		// 组目录：<组>/meshes/xxx.obj 的组目录是 <组>，否则就是 obj 所在目录
		fs::path groupDir = objDir;
		if (Lower(PathUtil::ToUtf8(objDir.filename())) == "meshes" && objDir.has_parent_path())
			groupDir = objDir.parent_path();

		struct Candidate { std::string prefix; int score; };
		std::vector<Candidate> candidates;

		const std::string objStem = Lower(PathUtil::ToUtf8(obj.stem()));
		std::error_code ec;

		for (fs::recursive_directory_iterator it(groupDir, fs::directory_options::skip_permission_denied, ec), end;
			it != end; it.increment(ec))
		{
			if (ec) break;
			if (it.depth() >= 3) it.disable_recursion_pending();

			std::error_code fec;
			if (!it->is_regular_file(fec) || fec) continue;

			const std::string ext = PathUtil::ToUtf8(it->path().extension());
			if (!IsImageExt(ext)) continue;

			const std::string nameLower = Lower(PathUtil::ToUtf8(it->path().filename()));
			const std::string extLower = Lower(ext);

			const char* const* keys = AlbedoKeys();
			for (int k = 0; k < 5; ++k)
			{
				const std::string tail = std::string(keys[k]) + extLower;
				if (!EndsWith(nameLower, tail)) continue;

				// 整个路径去掉 "_albedo.png" 之后剩下的就是前缀
				std::string prefix = PathUtil::ToUtf8(it->path());
				prefix.resize(prefix.size() - tail.size());

				int score = 0;
				const std::string prefixStem = Lower(PathUtil::ToUtf8(PathUtil::FromUtf8(prefix).stem()));
				if (prefixStem == objStem) score += 4;
				else if (prefixStem == StripMeshSuffix(objStem)) score += 2;

				// 放在 materials 目录里的优先（这是本项目的约定）
				const std::string parentLower = Lower(PathUtil::ToUtf8(it->path().parent_path().filename()));
				if (it->path().parent_path().filename() == "materials" ||
					it->path().parent_path().parent_path().filename() == "materials")
					score += 1;

				candidates.push_back({ prefix, score });
				break;
			}
		}

		// 退化情况：目录里只有一张不像数据图的图片（shoes 这种 texture_pbr_xxx.png），
		// 直接把它当基础色，其余贴图按同一前缀继续找。
		if (candidates.empty())
		{
			std::vector<std::string> images;
			for (fs::directory_iterator it(objDir, fs::directory_options::skip_permission_denied, ec), end;
				it != end && !ec; it.increment(ec))
			{
				std::error_code fec;
				if (!it->is_regular_file(fec) || fec) continue;
				if (!IsImageExt(PathUtil::ToUtf8(it->path().extension()))) continue;
				if (LooksLikeNormalOrData(Lower(PathUtil::ToUtf8(it->path().stem())))) continue;
				images.push_back(PathUtil::ToUtf8(it->path()));
			}

			if (images.size() == 1)
			{
				result.albedo = images[0];
				const std::string prefix = StripExt(images[0]);
				Probe(prefix, { "_normal", "_nrm" }, result.normal);
				Probe(prefix, { "_rough", "_roughness" }, result.rough);
				Probe(prefix, { "_metal", "_metallic" }, result.metal);
				Probe(prefix, { "_ao", "_occlusion", "_AO" }, result.ao);
				return result;
			}
			return result;
		}

		// 同名优先、materials 目录优先；分数相同时按路径排序，保证每次扫出来顺序一致
		std::stable_sort(candidates.begin(), candidates.end(),
			[](const Candidate& a, const Candidate& b)
			{
				if (a.score != b.score) return a.score > b.score;
				return a.prefix < b.prefix;
			});

		for (const Candidate& c : candidates)
		{
			MaterialSet m;
			Probe(c.prefix, { "_albedo", "_diffuse", "_basecolor", "_base_color", "_color" }, m.albedo);
			Probe(c.prefix, { "_normal", "_nrm" }, m.normal);
			Probe(c.prefix, { "_rough", "_roughness" }, m.rough);
			Probe(c.prefix, { "_metal", "_metallic" }, m.metal);
			Probe(c.prefix, { "_ao", "_occlusion", "_AO" }, m.ao);
			if (!m.albedo.empty()) return m;
		}

		return result;
	}

	// 对话框选中的单个 obj 的显示名
	inline std::string DisplayName(const std::string& objPath)
	{
		const fs::path p = PathUtil::FromUtf8(objPath);
		return PathUtil::ToUtf8(p.stem());
	}

	// 是不是 glTF 家族（.glb / .gltf）。这些文件自带材质，不套 OBJ 的贴图命名约定。
	inline bool IsGltfExt(const std::string& ext)
	{
		const std::string e = Lower(ext);
		return e == ".glb" || e == ".gltf";
	}

	// 扫描整个根目录。error 非空表示“没扫到东西/目录不存在”，不是致命错误。
	inline void Scan(const std::string& root, std::vector<Entry>& out, std::string& error)
	{
		out.clear();
		error.clear();

		const fs::path rootPath = PathUtil::FromUtf8(root);
		std::error_code ec;
		if (!fs::is_directory(rootPath, ec) || ec)
		{
			error = "找不到目录：" + root;
			return;
		}

		std::vector<fs::path> objs;
		for (fs::recursive_directory_iterator it(rootPath, fs::directory_options::skip_permission_denied, ec), end;
			it != end; it.increment(ec))
		{
			if (ec) break;
			std::error_code fec;
			if (!it->is_regular_file(fec) || fec) continue;

			const std::string ext = Lower(PathUtil::ToUtf8(it->path().extension()));
			if (ext != ".obj" && !IsGltfExt(ext)) continue;
			objs.push_back(it->path());
		}

		for (const fs::path& obj : objs)
		{
			Entry entry;
			entry.objPath = PathUtil::ToUtf8(obj);
			entry.fileName = PathUtil::ToUtf8(obj.filename());
			entry.objBytes = FileSize(entry.objPath);

			std::error_code rec;
			const fs::path rel = fs::relative(obj, rootPath, rec);
			if (!rec)
			{
				std::vector<std::string> parts;
				for (const auto& part : rel) parts.push_back(PathUtil::ToUtf8(part));
				if (parts.size() >= 2) entry.group = parts.front();
			}

			entry.name = entry.group.empty() ? PathUtil::ToUtf8(obj.stem()) : entry.group;

			// glTF 的材质在文件内部，不去扫旁边的图片（扫了也全是误配）
			const bool gltf = IsGltfExt(PathUtil::ToUtf8(obj.extension()));
			entry.gltf = gltf;
			if (!gltf) entry.materials = FindMaterials(entry.objPath);

			out.push_back(std::move(entry));
		}

		std::sort(out.begin(), out.end(),
			[](const Entry& a, const Entry& b)
			{
				if (a.group != b.group) return a.group < b.group;
				return a.fileName < b.fileName;
			});

		if (out.empty()) error = "该目录下没有 .obj / .glb / .gltf 文件";
	}
}
