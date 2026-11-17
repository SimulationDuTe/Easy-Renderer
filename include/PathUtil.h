#pragma once

// 路径与文件读取的小工具。
//
// 为什么值得单独一层：Windows 上 std::ifstream 和 stbi_load 收的是 char*，
// 内部走 ANSI 代码页。用户在对话框里选到的模型经常放在含中文的目录下
// （F:\作业\模型\xxx.obj），这种路径用窄字符打不开，会在“加载失败”上
// 白白卡半天。std::filesystem::path 在 Windows 上是宽字符，能正确落到
// CreateFileW，所以统一先转成 path 再交给标准库。

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace PathUtil
{
	// UTF-8（对话框、ImGui 里拿到的都是 UTF-8）→ 本地 path。
	// 万一传进来的其实是本地代码页而不是 UTF-8，u8path 可能抛异常，
	// 这里退回按原样构造，至少让纯 ASCII 路径永远可用。
	inline std::filesystem::path FromUtf8(const std::string& s)
	{
		if (s.empty()) return std::filesystem::path();
		try
		{
			return std::filesystem::u8path(s);
		}
		catch (...)
		{
			return std::filesystem::path(s);
		}
	}

	// path → UTF-8。C++17 的 u8string() 返回 std::string，C++20 返回 std::u8string，
	// 用 data()/size() 构造可以同时兼容，且不会踩到会抛异常的错误码重载。
	inline std::string ToUtf8(const std::filesystem::path& p)
	{
		try
		{
			const auto u8 = p.u8string();
			return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
		}
		catch (...)
		{
			return std::string();
		}
	}

	// 整个文件读进内存。贴图需要它：stbi_load 打不开的非 ASCII 路径，
	// 先用 path 读成字节，再 stbi_load_from_memory。
	inline bool ReadFile(const std::string& utf8Path, std::vector<unsigned char>& out)
	{
		out.clear();
		std::ifstream file(FromUtf8(utf8Path), std::ios::binary | std::ios::ate);
		if (!file) return false;

		const std::streamoff size = file.tellg();
		if (size <= 0) return false;

		out.resize(static_cast<size_t>(size));
		file.seekg(0, std::ios::beg);
		file.read(reinterpret_cast<char*>(out.data()), size);
		return static_cast<bool>(file);
	}
}
