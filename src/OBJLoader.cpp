#include "OBJLoader.h"

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "LoadProgress.h"
#include "PathUtil.h"

namespace
{
	// 解析 OBJ 的一个索引字段。
	// 正数是 1-based 绝对索引，负数是“从末尾往前数”的相对索引（OBJ 规范允许，
	// 不少导出器在合并网格时会用）。返回 false 表示这一项不合法，调用方跳过即可，
	// 不能抛异常——用户拖进来的模型什么样都有。
	bool ParseIndex(const std::string& token, int count, int& out)
	{
		if (token.empty() || count <= 0) return false;

		char* end = nullptr;
		errno = 0;
		const long value = std::strtol(token.c_str(), &end, 10);

		// 必须整串都是数字（允许 + / -）
		if (end == token.c_str() || *end != '\0' || errno != 0) return false;

		if (value > 0 && value <= static_cast<long>(count))
		{
			out = static_cast<int>(value) - 1;
			return true;
		}
		if (value < 0 && -value <= static_cast<long>(count))
		{
			out = count + static_cast<int>(value);
			return true;
		}
		return false;
	}

	// "1/2/3"、"1//3"、"1/2"、"1" → 顶点 / 纹理 / 法线三个索引（-1 表示没有）
	void SplitFaceToken(const std::string& token, int vCount, int vtCount, int vnCount, int idx[3])
	{
		idx[0] = idx[1] = idx[2] = -1;

		const size_t slash1 = token.find('/');
		if (slash1 == std::string::npos)
		{
			ParseIndex(token, vCount, idx[0]);
			return;
		}

		ParseIndex(token.substr(0, slash1), vCount, idx[0]);

		const size_t slash2 = token.find('/', slash1 + 1);
		if (slash2 == std::string::npos)
		{
			ParseIndex(token.substr(slash1 + 1), vtCount, idx[1]);
			return;
		}

		if (slash2 > slash1 + 1)
			ParseIndex(token.substr(slash1 + 1, slash2 - slash1 - 1), vtCount, idx[1]);

		ParseIndex(token.substr(slash2 + 1), vnCount, idx[2]);
	}

	struct Corner
	{
		int v = -1;
		int vt = -1;
		int vn = -1;
	};
}

bool loadOBJ(Mesh& mesh, const std::string& path)
{
	// 用 path 构造 ifstream：含中文的路径在 Windows 上只有宽字符版本能打开
	std::ifstream file(PathUtil::FromUtf8(path), std::ios::binary);
	if (!file) return false;

	// 清空旧数据
	mesh.vertices.clear();
	mesh.Normals.clear();
	mesh.Textures.clear();
	mesh.Faces.clear();

	// 按文件读取位置报告进度。42 万面的 OBJ 是整个加载里最慢的一环，
	// 不在文件内部报进度的话，进度条会在这里停很久，看着像卡死。
	const double fileSize = (double)LoadProgress::FileSize(path);

	std::string line;
	unsigned int lineNo = 0;
	while (std::getline(file, line))
	{
		// 每 8192 行更新一次：报告太频繁反而会被流位置查询拖慢
		if (((++lineNo) & 0x1FFFu) == 0 && fileSize > 0.0)
			LoadProgress::SetItemFraction((double)file.tellg() / fileSize);

		std::istringstream ss(line);
		std::string type;
		if (!(ss >> type)) continue;

		if (type == "v")
		{
			// 有的文件带顶点颜色/第六个分量，多读的字段忽略
			float x = 0, y = 0, z = 0;
			if (ss >> x >> y >> z) mesh.vertices.push_back(Vec3(x, y, z));
		}
		else if (type == "vn")
		{
			float x = 0, y = 0, z = 0;
			if (ss >> x >> y >> z) mesh.Normals.push_back(Vec3(x, y, z));
		}
		else if (type == "vt")
		{
			float u = 0, v = 0;
			if (ss >> u >> v) mesh.Textures.push_back(Vec3(u, v, 0));
		}
		else if (type == "f")
		{
			// 一个面可以是任意多边形：先把这一行的所有角收齐，再扇形三角化。
			// 老实现只读 3 个角，正面是四边形/五边形的模型会整块缺面。
			std::vector<Corner> corners;

			const int vCount = (int)mesh.vertices.size();
			const int vtCount = (int)mesh.Textures.size();
			const int vnCount = (int)mesh.Normals.size();

			std::string token;
			while (ss >> token)
			{
				int idx[3];
				SplitFaceToken(token, vCount, vtCount, vnCount, idx);
				if (idx[0] < 0) continue;     // 顶点索引无效 → 整个角丢掉

				Corner corner;
				corner.v = idx[0];
				corner.vt = idx[1];
				corner.vn = idx[2];
				corners.push_back(corner);
			}

			// 扇形三角化 (0, i, i+1)，绕序和原多边形一致，法线不会翻
			for (size_t i = 1; i + 1 < corners.size(); ++i)
			{
				Face face;
				const Corner tri[3] = { corners[0], corners[i], corners[i + 1] };
				for (int k = 0; k < 3; ++k)
				{
					face.v[k] = tri[k].v;
					face.vt[k] = tri[k].vt;
					face.vn[k] = tri[k].vn;
				}
				mesh.Faces.push_back(face);
			}
		}
		// mtllib / usemtl / o / g / s 这些不影响几何，交给外层按约定配材质
	}
	return true;
}
