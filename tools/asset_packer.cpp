// EasyRenderer 资源打包器（构建期宿主工具，控制台程序）
//
//   asset_packer pack   <out.pak> <dir> [dir...]   把若干目录打成 pak，目录名作为顶层前缀
//   asset_packer attach <exe> <pak>                把 pak 附加到 exe 末尾（幂等，可重复执行）
//
// pak 文件结构（全部小端）：
//   PakHeader { magic[8], u32 version, u32 count }
//   count × [ u32 pathLen | path[pathLen] | u64 offset | u64 size ]   offset 相对 pak 起点
//   各文件原始字节，按条目顺序连续排列
//
// 附加到 exe 后，exe 末尾固定 32 字节的 PakTrailer 记录载荷位置与内容哈希：
//   PakTrailer { magic[8], u64 pakOffset, u64 pakSize, u64 contentHash }
// 载荷位于 PE 映像之外，Windows 加载器会忽略，不影响 exe 正常执行。

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

static const char PACK_MAGIC[8] = { 'E', 'Z', 'R', 'P', 'A', 'K', '0', '1' };
static const char TRAIL_MAGIC[8] = { 'E', 'Z', 'R', 'P', 'A', 'K', 'T', 'R' };

#pragma pack(push, 1)
struct PakHeader { char magic[8]; uint32_t version; uint32_t count; };
struct PakEntry { uint32_t pathLen; uint64_t offset; uint64_t size; };
struct PakTrailer { char magic[8]; uint64_t pakOffset; uint64_t pakSize; uint64_t contentHash; };
#pragma pack(pop)

// 磁盘格式的固定尺寸。实际读写都逐字段进行，不依赖结构体内存布局，
// 所以这里刻意不对 PakEntry 做尺寸断言——它的对齐行为与格式无关了。
static constexpr uint32_t kPakVersion = 3;
static constexpr uint64_t kHeaderSize = 16;
static constexpr uint64_t kEntryFixedSize = 20;   // 4(pathLen) + 8(offset) + 8(size)
static constexpr uint64_t kTrailerSize = 32;

static uint64_t Fnv1a(const void* data, size_t n, uint64_t h = 1469598103934665603ULL)
{
    const unsigned char* p = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < n; ++i)
    {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

// 收集一个目录下的全部普通文件，rel 用正斜杠保存，便于跨平台一致。
// excludes 里的名字按「相对被收集目录的第一级子目录名」匹配，整棵子树都会被跳过。
static void CollectFiles(const fs::path& dir, const std::string& prefix,
                         const std::set<std::string>& excludes,
                         std::vector<std::pair<std::string, fs::path>>& out,
                         uint64_t& excludedFiles, uint64_t& excludedBytes)
{
    std::error_code ec;
    if (!fs::is_directory(dir, ec))
    {
        std::fprintf(stderr, "[asset_packer] 跳过不存在的目录：%s\n", dir.string().c_str());
        return;
    }

    // 目录名以结尾斜杠传入时 filename() 会是空的，往前退一级，避免生成 "/xxx" 这种
    // 被当成绝对路径的条目
    std::string name = prefix;
    if (name.empty()) name = dir.filename().generic_string();
    if (name.empty()) name = dir.parent_path().filename().generic_string();
    if (name.empty()) name = "assets";

    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec))
    {
        if (ec) break;
        std::error_code fec;
        if (!it->is_regular_file(fec) || fec) continue;

        fs::path rel = fs::relative(it->path(), dir, fec);
        if (fec || rel.empty()) continue;

        // 第一级子目录名命中排除表 → 整棵子树不打包
        const std::string first = rel.begin()->generic_string();
        if (excludes.count(first))
        {
            ++excludedFiles;
            std::error_code sec;
            excludedBytes += fs::file_size(it->path(), sec);
            continue;
        }

        out.emplace_back(name + "/" + rel.generic_string(), it->path());
    }
}

// 逐字节比较两个文件，用于确认哈希相同的两个文件内容真的一样
static bool SameContent(const fs::path& a, const fs::path& b)
{
    std::error_code ec;
    if (fs::file_size(a, ec) != fs::file_size(b, ec)) return false;

    std::ifstream fa(a, std::ios::binary);
    std::ifstream fb(b, std::ios::binary);
    if (!fa || !fb) return false;

    std::vector<char> ba(1 << 20), bb(1 << 20);
    for (;;)
    {
        fa.read(ba.data(), static_cast<std::streamsize>(ba.size()));
        fb.read(bb.data(), static_cast<std::streamsize>(bb.size()));
        std::streamsize na = fa.gcount();
        std::streamsize nb = fb.gcount();
        if (na != nb) return false;
        if (na == 0) break;
        if (std::memcmp(ba.data(), bb.data(), static_cast<size_t>(na)) != 0) return false;
    }
    return true;
}

static uint64_t HashFile(const fs::path& path, uint64_t& sizeOut)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) { sizeOut = 0; return 0; }

    uint64_t h = 1469598103934665603ULL;
    uint64_t total = 0;
    std::vector<char> buf(1 << 20);
    while (in)
    {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        std::streamsize got = in.gcount();
        if (got <= 0) break;
        h = Fnv1a(buf.data(), static_cast<size_t>(got), h);
        total += static_cast<uint64_t>(got);
    }
    sizeOut = total;
    return h;
}

static fs::path HashSidecar(const fs::path& pak)
{
    return fs::path(pak.string() + ".hash");
}

// ---------------------------------------------------------------- pack
static int DoPack(const fs::path& outPak, const std::vector<fs::path>& dirs,
                  const std::set<std::string>& excludes)
{
    std::vector<std::pair<std::string, fs::path>> files;
    uint64_t excludedFiles = 0, excludedBytes = 0;
    for (const fs::path& d : dirs)
        CollectFiles(d, d.filename().generic_string(), excludes, files, excludedFiles, excludedBytes);

    if (excludedFiles > 0)
        std::printf("[asset_packer] 按配置排除 %llu 个文件（%.2f MB）\n",
                    static_cast<unsigned long long>(excludedFiles),
                    static_cast<double>(excludedBytes) / (1024.0 * 1024.0));

    if (files.empty())
    {
        std::fprintf(stderr, "[asset_packer] 没有收集到任何资源文件\n");
        return 1;
    }

    // 排序保证输出稳定，增量构建才不会因为遍历顺序抖动而重打包
    std::sort(files.begin(), files.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    std::error_code ec;
    if (fs::exists(outPak, ec))
    {
        auto pakTime = fs::last_write_time(outPak, ec);
        bool upToDate = !ec;
        for (const auto& f : files)
        {
            auto t = fs::last_write_time(f.second, ec);
            if (ec || t > pakTime) { upToDate = false; break; }
        }

        // 时间戳说没变还不够：版本号和排除列表对不上也必须重打，
        // 否则会把一个旧布局 / 少排除了某些目录的 pak 一直带进 exe
        bool versionOk = false;
        if (upToDate && fs::exists(HashSidecar(outPak), ec))
        {
            // 侧车格式：pakSize hash [exclude...]
            std::set<std::string> sideExcludes;
            {
                std::ifstream side(HashSidecar(outPak));
                uint64_t s = 0, h = 0;
                side >> s >> h;
                std::string token;
                while (side >> token) sideExcludes.insert(token);
            }

            std::ifstream probe(outPak, std::ios::binary);
            char magic[8] = { 0 };
            uint32_t version = 0;
            probe.read(magic, 8);
            probe.read(reinterpret_cast<char*>(&version), 4);
            versionOk = probe && std::memcmp(magic, PACK_MAGIC, 8) == 0 &&
                        version == kPakVersion && sideExcludes == excludes;
            if (!versionOk)
                std::fprintf(stderr, "[asset_packer] 现有 pak 版本或排除列表不符，重新打包\n");
        }

        if (upToDate && versionOk)
        {
            std::printf("[asset_packer] %s 已是最新（%zu 个文件），跳过\n",
                        outPak.filename().string().c_str(), files.size());
            return 0;
        }
    }

    // 先把每个文件的大小和内容哈希算出来，为去重做准备
    struct Item
    {
        std::string pakPath;
        fs::path    file;
        uint64_t    size = 0;
        uint64_t    hash = 0;
        uint64_t    offset = 0;
        bool        dup = false;
    };

    std::vector<Item> items;
    items.reserve(files.size());
    for (const auto& f : files)
    {
        Item it;
        it.pakPath = f.first;
        it.file = f.second;

        std::error_code sec;
        it.size = fs::file_size(it.file, sec);
        if (sec) { std::fprintf(stderr, "[asset_packer] 读不到大小：%s\n", f.first.c_str()); return 1; }

        uint64_t hashedSize = 0;
        it.hash = HashFile(it.file, hashedSize);
        if (hashedSize != it.size)
        {
            std::fprintf(stderr, "[asset_packer] 读取不完整：%s\n", f.first.c_str());
            return 1;
        }
        items.push_back(std::move(it));
    }

    // 条目表长度：头 16 字节 + 每条 (4 字节 pathLen + 路径 + 8 字节 offset + 8 字节 size)
    uint64_t tableSize = kHeaderSize;
    for (const auto& it : items)
        tableSize += kEntryFixedSize + it.pakPath.size();

    // 分配数据偏移。内容完全相同的文件只存一份，两条条目指向同一段数据 ——
    // 场景之间重复引用的贴图能省下一大块体积。
    std::map<std::pair<uint64_t, uint64_t>, size_t> seen;
    uint64_t cursor = tableSize;
    uint64_t dedupSaved = 0;
    for (size_t i = 0; i < items.size(); ++i)
    {
        Item& it = items[i];
        const auto key = std::make_pair(it.size, it.hash);
        auto found = seen.find(key);

        if (found != seen.end() && SameContent(items[found->second].file, it.file))
        {
            it.offset = items[found->second].offset;
            it.dup = true;
            dedupSaved += it.size;
            continue;
        }

        it.offset = cursor;
        cursor += it.size;
        if (found == seen.end()) seen.emplace(key, i);
    }

    std::ofstream out(outPak, std::ios::binary | std::ios::trunc);
    if (!out)
    {
        std::fprintf(stderr, "[asset_packer] 无法写入 %s\n", outPak.string().c_str());
        return 1;
    }

    // 逐字段写，格式与编译器对齐规则无关
    const uint32_t version = kPakVersion;
    const uint32_t count = static_cast<uint32_t>(items.size());
    out.write(PACK_MAGIC, 8);
    out.write(reinterpret_cast<const char*>(&version), 4);
    out.write(reinterpret_cast<const char*>(&count), 4);

    for (const Item& it : items)
    {
        const uint32_t pathLen = static_cast<uint32_t>(it.pakPath.size());
        out.write(reinterpret_cast<const char*>(&pathLen), 4);
        out.write(it.pakPath.data(), static_cast<std::streamsize>(it.pakPath.size()));
        out.write(reinterpret_cast<const char*>(&it.offset), 8);
        out.write(reinterpret_cast<const char*>(&it.size), 8);
    }

    std::vector<char> buf(1 << 20);
    uint64_t written = 0;
    for (const Item& it : items)
    {
        if (it.dup) continue;   // 内容已由先前的条目写入

        std::ifstream in(it.file, std::ios::binary);
        if (!in) { std::fprintf(stderr, "[asset_packer] 打不开：%s\n", it.pakPath.c_str()); return 1; }
        while (in)
        {
            in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
            std::streamsize got = in.gcount();
            if (got <= 0) break;
            out.write(buf.data(), got);
            written += static_cast<uint64_t>(got);
        }
    }
    out.close();
    if (!out)
    {
        std::fprintf(stderr, "[asset_packer] 写入 pak 失败（磁盘空间不足？）\n");
        return 1;
    }

    if (written != cursor - tableSize)
    {
        std::fprintf(stderr, "[asset_packer] 载荷长度不一致：写了 %llu，预期 %llu\n",
                     static_cast<unsigned long long>(written),
                     static_cast<unsigned long long>(cursor - tableSize));
        return 1;
    }

    uint64_t pakSize = 0;
    uint64_t hash = HashFile(outPak, pakSize);

    std::ofstream side(HashSidecar(outPak), std::ios::trunc);
    side << pakSize << " " << hash;
    for (const auto& e : excludes) side << " " << e;
    side << "\n";
    side.close();

    std::printf("[asset_packer] 打包完成：%zu 个文件，%.2f MB",
                items.size(), static_cast<double>(pakSize) / (1024.0 * 1024.0));
    if (dedupSaved > 0)
        std::printf("（内容去重省下 %.2f MB）", static_cast<double>(dedupSaved) / (1024.0 * 1024.0));
    std::printf("\n");
    return 0;
}

// -------------------------------------------------------------- attach
static int DoAttach(const fs::path& exe, const fs::path& pak)
{
    std::error_code ec;
    if (!fs::exists(exe, ec) || !fs::is_regular_file(exe, ec))
    {
        std::fprintf(stderr, "[asset_packer] exe 不存在：%s\n", exe.string().c_str());
        return 1;
    }
    if (!fs::exists(pak, ec))
    {
        std::fprintf(stderr, "[asset_packer] pak 不存在：%s\n", pak.string().c_str());
        return 1;
    }

    uint64_t pakSize = fs::file_size(pak, ec);
    if (ec) { std::fprintf(stderr, "[asset_packer] 读不到 pak 大小\n"); return 1; }

    // 正常情况下 pack 已经算好哈希写在边框文件里，这里只做一次 stat，
    // 避免每次构建都重读整个 pak
    uint64_t pakHash = 0;
    {
        uint64_t sideSize = 0, sideHash = 0;
        std::ifstream side(HashSidecar(pak));
        if (side) side >> sideSize >> sideHash;
        if (sideHash != 0 && sideSize == pakSize) pakHash = sideHash;
    }
    if (pakHash == 0)
    {
        uint64_t realSize = 0;
        pakHash = HashFile(pak, realSize);
        pakSize = realSize;
    }

    uint64_t exeSize = fs::file_size(exe, ec);
    if (ec) { std::fprintf(stderr, "[asset_packer] 读不到 exe 大小\n"); return 1; }

    uint64_t keepBytes = exeSize;
    bool already = false;

    if (exeSize >= kTrailerSize)
    {
        std::ifstream in(exe, std::ios::binary);
        in.seekg(static_cast<std::streamoff>(exeSize - kTrailerSize));
        char magic[8] = { 0 };
        uint64_t oldOffset = 0, oldSize = 0, oldHash = 0;
        in.read(magic, 8);
        in.read(reinterpret_cast<char*>(&oldOffset), 8);
        in.read(reinterpret_cast<char*>(&oldSize), 8);
        in.read(reinterpret_cast<char*>(&oldHash), 8);
        if (in && std::memcmp(magic, TRAIL_MAGIC, 8) == 0)
        {
            if (oldHash == pakHash && oldSize == pakSize) already = true;
            else keepBytes = oldOffset;   // 旧载荷先切掉，避免重复堆叠
        }
    }

    if (already)
    {
        std::printf("[asset_packer] %s 已含最新载荷，跳过附加\n", exe.filename().string().c_str());
        return 0;
    }

    if (keepBytes != exeSize)
    {
        fs::resize_file(exe, keepBytes, ec);
        if (ec)
        {
            std::fprintf(stderr, "[asset_packer] 无法截断 exe（可能正在运行）：%s\n", exe.string().c_str());
            return 1;
        }
    }

    {
        std::ofstream out(exe, std::ios::binary | std::ios::app);
        std::ifstream in(pak, std::ios::binary);
        if (!out || !in) { std::fprintf(stderr, "[asset_packer] 打开失败\n"); return 1; }

        std::vector<char> buf(4 << 20);
        while (in)
        {
            in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
            std::streamsize got = in.gcount();
            if (got <= 0) break;
            out.write(buf.data(), got);
        }

        // 尾标记同样逐字段写
        const uint64_t trailerOffset = keepBytes;
        const uint64_t trailerPakSize = pakSize;
        const uint64_t trailerHash = pakHash;
        out.write(TRAIL_MAGIC, 8);
        out.write(reinterpret_cast<const char*>(&trailerOffset), 8);
        out.write(reinterpret_cast<const char*>(&trailerPakSize), 8);
        out.write(reinterpret_cast<const char*>(&trailerHash), 8);
        out.close();
        if (!out)
        {
            std::fprintf(stderr, "[asset_packer] 附加载荷时写入失败（磁盘空间不足？）\n");
            return 1;
        }
    }

    // 用实际文件大小兜底校验一遍，避免静默产出半截载荷
    {
        uint64_t finalSize = fs::file_size(exe, ec);
        uint64_t expect = keepBytes + pakSize + kTrailerSize;
        if (ec || finalSize != expect)
        {
            std::fprintf(stderr, "[asset_packer] 附加后 exe 大小 %llu，预期 %llu\n",
                         static_cast<unsigned long long>(finalSize),
                         static_cast<unsigned long long>(expect));
            return 1;
        }
    }

    std::printf("[asset_packer] 已附加 %.2f MB 载荷到 %s（总大小 %.2f MB）\n",
                static_cast<double>(pakSize) / (1024.0 * 1024.0),
                exe.filename().string().c_str(),
                static_cast<double>(keepBytes + pakSize + kTrailerSize) / (1024.0 * 1024.0));
    return 0;
}

// ---------------------------------------------------------------- main
int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr,
            "用法：\n"
            "  asset_packer pack   <out.pak> <dir> [dir...] [--exclude=<一级子目录名> ...]\n"
            "  asset_packer attach <exe> <pak>\n"
            "\n"
            "pack 会把每个 dir 按其目录名作为顶层前缀收进 pak。\n"
            "--exclude 按「相对被收集目录的第一级子目录名」跳过整棵子树。\n"
            "内容完全相同的文件只存一份，多条条目共享同一段数据。\n");
        return 2;
    }

    const std::string mode = argv[1];
    try
    {
        if (mode == "pack")
        {
            if (argc < 4) { std::fprintf(stderr, "pack 需要至少一个目录\n"); return 2; }

            std::vector<fs::path> dirs;
            std::set<std::string> excludes;
            for (int i = 3; i < argc; ++i)
            {
                const std::string arg = argv[i];
                const std::string prefix = "--exclude=";
                if (arg.rfind(prefix, 0) == 0)
                {
                    const std::string name = arg.substr(prefix.size());
                    if (!name.empty()) excludes.insert(name);
                }
                else
                {
                    dirs.emplace_back(arg);
                }
            }
            if (dirs.empty()) { std::fprintf(stderr, "pack 需要至少一个目录\n"); return 2; }

            return DoPack(fs::path(argv[2]), dirs, excludes);
        }
        if (mode == "attach")
        {
            if (argc < 4) { std::fprintf(stderr, "attach 需要 <exe> <pak>\n"); return 2; }
            return DoAttach(fs::path(argv[2]), fs::path(argv[3]));
        }
    }
    catch (const std::exception& e)
    {
        std::fprintf(stderr, "[asset_packer] 异常：%s\n", e.what());
        return 1;
    }

    std::fprintf(stderr, "[asset_packer] 未知模式：%s\n", mode.c_str());
    return 2;
}
