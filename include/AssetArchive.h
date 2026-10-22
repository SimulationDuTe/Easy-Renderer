#pragma once

// 内嵌资源的运行时释放。
//
// exe 末尾由 asset_packer attach 附加了一份资源载荷（scenes/ 与 resources/）。
// 首次运行时把它释放到用户目录，之后每次启动直接复用，最后把工作目录切过去。
// 这样场景加载、贴图加载那些相对路径代码一行都不用改。
//
// 如果 exe 里没有载荷（例如只链接了、没跑过 attach），会先看 exe 目录里有没有
// scenes/，有就用它当工作目录，没有就保持调用者原本的工作目录。

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace AssetArchive
{
	namespace fs = std::filesystem;

	//==================================================================
	// 诊断：任何一步失败都记下「哪一步 + 哪个路径 + 什么错误」
	//==================================================================
	inline std::string& ErrorLog()
	{
		static std::string log;
		return log;
	}

	inline void Note(const std::string& line)
	{
		std::string& log = ErrorLog();
		if (log.size() < 4000)
		{
			log += line;
			log += "\n";
		}
	}

	inline const std::string& LastError() { return ErrorLog(); }

	// 把诊断信息写到 exe 同目录，方便用户复制粘贴
	inline void DumpLogNextToExe(const fs::path& exe)
	{
		if (ErrorLog().empty()) return;
		fs::path p = exe.parent_path() / L"EasyRenderer.log";
		std::ofstream f(p, std::ios::binary | std::ios::trunc);
		if (f) f << ErrorLog();
	}

	//==================================================================
	// pak 格式：字段逐字节读写，结构体只用于聚合，尺寸都有静态断言兜底
	//==================================================================
	inline const char* TrailMagic() { return "EZRPAKTR"; }
	inline const char* PackMagic() { return "EZRPAK01"; }
	inline uint32_t PakVersion() { return 3; }

	// 只保留读取端真正按结构体整体读取的两个；条目表是逐个字段读的，
	// 不对结构体对齐做任何假设，因此也就不会因对齐差异错位。
#pragma pack(push, 1)
	struct PakHeader { char magic[8]; uint32_t version; uint32_t count; };
	struct PakTrailer { char magic[8]; uint64_t pakOffset; uint64_t pakSize; uint64_t contentHash; };
#pragma pack(pop)

	static_assert(sizeof(PakHeader) == 16, "PakHeader 必须是 16 字节");
	static_assert(sizeof(PakTrailer) == 32, "PakTrailer 必须是 32 字节");

	// 把可能含二进制的内容转成十六进制文本，保证日志永远是合法可读文本
	inline std::string HexPreview(const std::string& s, size_t maxBytes = 48)
	{
		static const char* digits = "0123456789ABCDEF";
		std::string out;
		size_t n = s.size() < maxBytes ? s.size() : maxBytes;
		for (size_t i = 0; i < n; ++i)
		{
			unsigned char c = static_cast<unsigned char>(s[i]);
			out += digits[c >> 4];
			out += digits[c & 0x0F];
			out += ' ';
		}
		if (s.size() > n) out += "...";
		return out;
	}

	// UTF-8 转本地宽字符路径，避免用户名含中文时路径解析失败
	inline fs::path PathFromUtf8(const std::string& s)
	{
#ifdef _WIN32
		if (s.empty()) return fs::path();
		int need = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
		if (need <= 0) return fs::path(s);
		std::wstring w((size_t)need, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), need);
		return fs::path(w);
#else
		return fs::path(s);
#endif
	}

	inline fs::path ExePath()
	{
#ifdef _WIN32
		std::vector<wchar_t> buf(32768, L'\0');
		DWORD n = GetModuleFileNameW(nullptr, buf.data(), (DWORD)buf.size());
		if (n == 0 || n >= buf.size()) return fs::path();
		return fs::path(std::wstring(buf.data(), n));
#else
		std::error_code ec;
		return fs::read_symlink("/proc/self/exe", ec);
#endif
	}

	// 依次尝试的释放位置：优先用户目录，其次临时目录，最后 exe 同目录
	inline std::vector<fs::path> CandidateDirs(const fs::path& exe)
	{
		std::vector<fs::path> dirs;
#ifdef _WIN32
		const wchar_t* lad = _wgetenv(L"LOCALAPPDATA");
		if (lad && *lad) dirs.push_back(fs::path(lad) / L"EasyRenderer" / L"assets");

		const wchar_t* tmp = _wgetenv(L"TEMP");
		if (tmp && *tmp) dirs.push_back(fs::path(tmp) / L"EasyRenderer_assets");
#else
		std::error_code tec;
		fs::path tmp = fs::temp_directory_path(tec);
		if (!tec) dirs.push_back(tmp / "EasyRenderer_assets");
#endif
		if (!exe.parent_path().empty())
			dirs.push_back(exe.parent_path() / L"EasyRenderer_assets");
		return dirs;
	}

	inline bool ReadStamp(const fs::path& stamp, uint64_t& pakSize, uint64_t& hash)
	{
		std::ifstream f(stamp, std::ios::binary);
		if (!f) return false;
		f.read(reinterpret_cast<char*>(&pakSize), sizeof(pakSize));
		f.read(reinterpret_cast<char*>(&hash), sizeof(hash));
		return static_cast<bool>(f);
	}

	inline void WriteStamp(const fs::path& stamp, uint64_t pakSize, uint64_t hash)
	{
		std::ofstream f(stamp, std::ios::binary | std::ios::trunc);
		if (!f) return;
		f.write(reinterpret_cast<const char*>(&pakSize), sizeof(pakSize));
		f.write(reinterpret_cast<const char*>(&hash), sizeof(hash));
	}

	inline std::string Utf8(const fs::path& p)
	{
		// 仅用于诊断输出。u8string() 在 C++17 返回 std::string、C++20 返回 std::u8string，
		// 用 data()/size() 构造可同时兼容两者，且没有会抛异常的错误码重载。
		try
		{
			const auto u8 = p.u8string();
			return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
		}
		catch (...)
		{
			return "<路径转换失败>";
		}
	}

	// 把载荷逐条释放到 target
	inline bool Extract(const fs::path& exe, const PakTrailer& trailer, const fs::path& target)
	{
		std::ifstream in(exe, std::ios::binary);
		if (!in)
		{
			Note("[1] 打不开自身 exe：" + Utf8(exe));
			return false;
		}

		in.seekg(static_cast<std::streamoff>(trailer.pakOffset));
		PakHeader header{};
		in.read(reinterpret_cast<char*>(&header), sizeof(header));
		if (!in)
		{
			Note("[2] 读不到 pak 头（offset=" + std::to_string(trailer.pakOffset) + "）");
			return false;
		}
		if (std::memcmp(header.magic, PackMagic(), 8) != 0)
		{
			Note("[3] pak 头魔数不符，读到：" + HexPreview(std::string(header.magic, 8)));
			return false;
		}
		if (header.version != PakVersion())
		{
			Note("[3b] pak 版本不符，读到 " + std::to_string(header.version) +
				"，需要 " + std::to_string(PakVersion()) + "（请重新构建以重打资源）");
			return false;
		}
		if (header.count == 0 || header.count > 100000)
		{
			Note("[4] 条目数异常：" + std::to_string(header.count));
			return false;
		}

		struct Item { std::string rel; uint64_t offset; uint64_t size; };
		std::vector<Item> items;
		items.reserve(header.count);

		for (uint32_t i = 0; i < header.count; ++i)
		{
			uint32_t pathLen = 0;
			in.read(reinterpret_cast<char*>(&pathLen), sizeof(pathLen));
			if (!in || pathLen == 0 || pathLen > 4096)
			{
				Note("[5] 第 " + std::to_string(i) + " 个条目 pathLen 异常：" + std::to_string(pathLen));
				return false;
			}

			Item item;
			item.rel.resize(pathLen);
			in.read(item.rel.data(), pathLen);
			in.read(reinterpret_cast<char*>(&item.offset), sizeof(item.offset));
			in.read(reinterpret_cast<char*>(&item.size), sizeof(item.size));
			if (!in)
			{
				Note("[6] 第 " + std::to_string(i) + " 个条目读取中断，已读内容：" + HexPreview(item.rel));
				return false;
			}

			// 只接受干净的相对路径，挡住绝对路径和 ../ 越权写入
			if (item.rel[0] == '/' || item.rel[0] == '\\' ||
				item.rel.find("..") != std::string::npos ||
				item.rel.find(':') != std::string::npos)
			{
				Note("[7] 第 " + std::to_string(i) + " 个条目路径不合法：" + HexPreview(item.rel));
				return false;
			}

			items.push_back(std::move(item));
		}

		std::error_code rec;
		fs::create_directories(target, rec);
		std::error_code cec;
		if (!fs::is_directory(target, cec))
		{
			Note("[8] 建目录失败：" + Utf8(target) + " → " + rec.message());
			return false;
		}

		std::vector<char> buf(1 << 20);
		for (const Item& item : items)
		{
			fs::path outPath = target / PathFromUtf8(item.rel);
			if (outPath.has_parent_path())
			{
				std::error_code dec;
				fs::create_directories(outPath.parent_path(), dec);
			}

			// seekg 遇到置位的 failbit 会直接失效，先清状态
			in.clear();
			in.seekg(static_cast<std::streamoff>(trailer.pakOffset + item.offset));
			if (!in)
			{
				Note("[9] 定位载荷失败：" + item.rel);
				return false;
			}

			std::ofstream out(outPath, std::ios::binary | std::ios::trunc);
			if (!out)
			{
				Note("[10] 无法写入：" + Utf8(outPath));
				return false;
			}

			uint64_t left = item.size;
			while (left > 0)
			{
				size_t chunk = static_cast<size_t>(left < buf.size() ? left : buf.size());
				in.read(buf.data(), static_cast<std::streamsize>(chunk));
				if (in.gcount() != static_cast<std::streamsize>(chunk))
				{
					Note("[11] 读取载荷数据不足：" + item.rel);
					return false;
				}
				out.write(buf.data(), static_cast<std::streamsize>(chunk));
				if (!out)
				{
					Note("[12] 写入中断：" + Utf8(outPath) + "（磁盘空间不足？）");
					return false;
				}
				left -= chunk;
			}
			out.close();
			if (!out)
			{
				Note("[13] 关闭文件失败：" + Utf8(outPath));
				return false;
			}

			std::error_code sec;
			uint64_t realSize = fs::file_size(outPath, sec);
			if (sec || realSize != item.size)
			{
				Note("[14] 落盘大小不符：" + Utf8(outPath) +
					" 期望 " + std::to_string(item.size) + " 实际 " + std::to_string(realSize));
				return false;
			}
		}
		return true;
	}

	// 没有内嵌载荷时的退路：exe 目录里确实带 scenes/ 就用它当工作目录，
	// 否则保持调用者原本的工作目录（方便从源码树根目录直接跑起来）
	inline void UseExeDirIfUsable(const fs::path& exe)
	{
		std::error_code ec;
		fs::path dir = exe.parent_path();
		if (dir.empty()) return;
		if (fs::exists(dir / L"scenes", ec))
			fs::current_path(dir, ec);
	}

	// 入口：准备工作目录，成功返回 true
	inline bool EnsureAssets()
	{
		std::error_code ec;
		fs::path exe = ExePath();
		if (exe.empty())
		{
			Note("[0] 拿不到 exe 路径");
			DumpLogNextToExe(fs::current_path());
			return true;
		}

		uint64_t exeSize = fs::file_size(exe, ec);
		if (ec || exeSize < sizeof(PakTrailer))
		{
			UseExeDirIfUsable(exe);
			return true;
		}

		PakTrailer trailer{};
		{
			std::ifstream in(exe, std::ios::binary);
			if (!in) { UseExeDirIfUsable(exe); return true; }
			in.seekg(static_cast<std::streamoff>(exeSize - sizeof(PakTrailer)));
			in.read(reinterpret_cast<char*>(&trailer), sizeof(trailer));
			if (!in || std::memcmp(trailer.magic, TrailMagic(), 8) != 0)
			{
				UseExeDirIfUsable(exe);
				return true;
			}
		}

		if (trailer.pakSize == 0 || trailer.pakOffset >= exeSize)
		{
			Note("[15] 尾标记数值不合理：offset=" + std::to_string(trailer.pakOffset) +
				" size=" + std::to_string(trailer.pakSize) +
				" exeSize=" + std::to_string(exeSize));
			DumpLogNextToExe(exe);
			return false;
		}

		for (const fs::path& cache : CandidateDirs(exe))
		{
			fs::path stamp = cache / L".stamp";

			// 已经释放过同一份载荷，直接复用
			uint64_t stampedSize = 0, stampedHash = 0;
			if (ReadStamp(stamp, stampedSize, stampedHash) &&
				stampedSize == trailer.pakSize && stampedHash == trailer.contentHash)
			{
				fs::current_path(cache, ec);
				if (!ec) return true;
				Note("[16] 切换工作目录失败：" + Utf8(cache) + " → " + ec.message());
			}

			// 载荷变了（换了构建、改了排除列表）：先清掉旧内容，
			// 免得上一版留下的文件一直占着磁盘
			if (fs::exists(cache, ec))
			{
				std::error_code rec;
				fs::remove_all(cache, rec);
			}

			if (Extract(exe, trailer, cache))
			{
				WriteStamp(stamp, trailer.pakSize, trailer.contentHash);
				std::error_code chd;
				fs::current_path(cache, chd);
				if (!chd) return true;
				Note("[17] 释放成功但切换工作目录失败：" + Utf8(cache) + " → " + chd.message());
				continue;
			}

			Note("（位置 " + Utf8(cache) + " 不可用，尝试下一个）");
		}

		DumpLogNextToExe(exe);
		return false;
	}
}
