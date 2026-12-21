#include "itsl3/TarGzArchive.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <miniz.h>
#include <vector>
#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace itsl3 {
namespace {

void setError(std::string* error, const std::string& message) {
    if (error) *error = message;
}

std::string normalizeName(std::string name) {
    std::replace(name.begin(), name.end(), '\\', '/');
    while (name.rfind("./", 0) == 0) name.erase(0, 2);
    return name;
}

// 跳过 gzip 头（10 字节固定头 + 可选 FEXTRA / FNAME / FCOMMENT / FHCRC），停在 raw deflate 数据起始处
bool skipGzipHeader(std::ifstream& in) {
    unsigned char header[10];
    if (!in.read(reinterpret_cast<char*>(header), 10)) return false;
    if (header[0] != 0x1f || header[1] != 0x8b || header[2] != 8) return false;
    const unsigned char flags = header[3];
    if (flags & 0x04) { // FEXTRA
        unsigned char extraLen[2];
        if (!in.read(reinterpret_cast<char*>(extraLen), 2)) return false;
        const std::streamoff len = static_cast<std::streamoff>(extraLen[0] | (extraLen[1] << 8));
        in.seekg(len, std::ios::cur);
    }
    const auto skipZeroTerminated = [&in]() {
        char c = 0;
        while (in.get(c)) {
            if (c == '\0') return true;
        }
        return false;
    };
    if ((flags & 0x08) && !skipZeroTerminated()) return false; // FNAME
    if ((flags & 0x10) && !skipZeroTerminated()) return false; // FCOMMENT
    if (flags & 0x02) in.seekg(2, std::ios::cur);              // FHCRC
    return in.good();
}

// 把 gzip 文件整体解压进内存（陶瓦联机核心包约 10MB，解压后 < 64MB）
bool gunzipFile(const std::string& path, std::vector<unsigned char>& out, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        setError(error, "无法打开压缩包");
        return false;
    }
    if (!skipGzipHeader(in)) {
        setError(error, "不是有效的 gzip 压缩包");
        return false;
    }
    mz_stream stream{};
    if (mz_inflateInit2(&stream, -MZ_DEFAULT_WINDOW_BITS) != MZ_OK) {
        setError(error, "解压器初始化失败");
        return false;
    }
    constexpr size_t kChunk = 64 * 1024;
    constexpr size_t kMaxOutput = 512ull * 1024 * 1024;
    std::vector<unsigned char> inBuf(kChunk);
    std::vector<unsigned char> outBuf(kChunk);
    bool ok = false;
    bool eof = false;
    for (;;) {
        if (stream.avail_in == 0 && !eof) {
            in.read(reinterpret_cast<char*>(inBuf.data()), static_cast<std::streamsize>(kChunk));
            const std::streamsize n = in.gcount();
            if (n <= 0) eof = true;
            stream.next_in = inBuf.data();
            stream.avail_in = static_cast<unsigned int>(n > 0 ? n : 0);
        }
        stream.next_out = outBuf.data();
        stream.avail_out = static_cast<unsigned int>(kChunk);
        const int ret = mz_inflate(&stream, MZ_NO_FLUSH);
        const size_t produced = kChunk - stream.avail_out;
        if (produced > 0) {
            if (out.size() + produced > kMaxOutput) {
                setError(error, "解压后内容过大");
                break;
            }
            out.insert(out.end(), outBuf.data(), outBuf.data() + produced);
        }
        if (ret == MZ_STREAM_END) {
            ok = true;
            break;
        }
        if (ret == MZ_OK) continue;
        if (ret == MZ_BUF_ERROR) {
            if (eof && stream.avail_in == 0 && produced == 0) {
                setError(error, "压缩包数据不完整");
                break;
            }
            if (eof && produced == 0 && stream.avail_in == 0) {
                setError(error, "压缩包数据不完整");
                break;
            }
            continue;
        }
        setError(error, "解压失败（压缩包可能已损坏）");
        break;
    }
    mz_inflateEnd(&stream);
    if (!ok && (error == nullptr || error->empty())) setError(error, "压缩包数据不完整");
    return ok;
}

std::string readString(const unsigned char* data, size_t maxLen) {
    size_t len = 0;
    while (len < maxLen && data[len] != 0) ++len;
    return std::string(reinterpret_cast<const char*>(data), len);
}

// tar 的数字字段：八进制 ASCII，或 GNU base-256（首字节最高位为 1）
uint64_t parseNumber(const unsigned char* data, size_t len) {
    if (len == 0) return 0;
    if (data[0] & 0x80) {
        uint64_t value = 0;
        for (size_t i = 1; i < len; ++i) value = (value << 8) | data[i];
        return value;
    }
    uint64_t value = 0;
    size_t i = 0;
    while (i < len && (data[i] == ' ' || data[i] == 0)) ++i;
    for (; i < len; ++i) {
        const unsigned char c = data[i];
        if (c < '0' || c > '7') break;
        value = value * 8 + static_cast<uint64_t>(c - '0');
    }
    return value;
}

bool isZeroBlock(const unsigned char* block) {
    for (size_t i = 0; i < 512; ++i) {
        if (block[i] != 0) return false;
    }
    return true;
}

} // namespace

bool TarGzArchive::isSafeEntryName(const std::string& name) {
    const std::string normalized = normalizeName(name);
    if (normalized.empty()) return false;
    if (normalized.front() == '/') return false;
    if (normalized.size() >= 2 && normalized[1] == ':' && normalized[0] != '\0') return false; // 盘符
    const std::filesystem::path relative(normalized);
    for (const auto& part : relative) {
        if (part == "..") return false;
    }
    return true;
}

int TarGzArchive::extractAll(const std::string& archivePath, const std::string& destDir, std::string* error) {
    std::vector<unsigned char> data;
    if (!gunzipFile(archivePath, data, error)) return -1;
    if (data.size() < 512) {
        setError(error, "压缩包内容不是有效的 tar 归档");
        return -1;
    }
    int files = 0;
    std::string pendingLongName;
    size_t pos = 0;
    while (pos + 512 <= data.size()) {
        const unsigned char* header = data.data() + pos;
        if (isZeroBlock(header)) break;
        std::string name = readString(header, 100);
        const std::string prefix = readString(header + 345, 155);
        if (!prefix.empty()) name = prefix + "/" + name;
        const uint64_t size = parseNumber(header + 124, 12);
        const unsigned mode = static_cast<unsigned>(parseNumber(header + 100, 8));
        const char type = static_cast<char>(header[156]);
        pos += 512;
        if (size > data.size() - pos) {
            setError(error, "tar 归档数据不完整");
            return -1;
        }
        if (type == 'L') { // GNU long name
            pendingLongName.assign(reinterpret_cast<const char*>(data.data() + pos),
                                   static_cast<size_t>(size));
            while (!pendingLongName.empty() && pendingLongName.back() == '\0') pendingLongName.pop_back();
        } else if (type == 'x' || type == 'g' || type == 'K') {
            // pax 扩展头：跳过，不参与解压
        } else {
            if (!pendingLongName.empty()) {
                name = pendingLongName;
                pendingLongName.clear();
            }
            const std::string normalized = normalizeName(name);
            if (type == '0' || type == '\0' || type == '7') {
                if (!isSafeEntryName(normalized)) {
                    setError(error, "压缩包包含不安全的路径：" + normalized);
                    return -1;
                }
                const std::filesystem::path target = std::filesystem::path(destDir) / std::filesystem::path(normalized);
                std::error_code ec;
                if (target.has_parent_path()) std::filesystem::create_directories(target.parent_path(), ec);
                std::ofstream out(target, std::ios::binary | std::ios::trunc);
                if (!out) {
                    setError(error, "无法写入文件：" + target.string());
                    return -1;
                }
                if (size > 0) {
                    out.write(reinterpret_cast<const char*>(data.data() + pos), static_cast<std::streamsize>(size));
                }
                out.close();
                if (!out) {
                    setError(error, "写入文件失败：" + target.string());
                    return -1;
                }
#ifndef _WIN32
                ::chmod(target.c_str(), (mode & 0111) ? 0755 : 0644);
#endif
                ++files;
            } else if (type == '5') {
                if (isSafeEntryName(normalized)) {
                    std::error_code ec;
                    std::filesystem::create_directories(std::filesystem::path(destDir) / std::filesystem::path(normalized), ec);
                }
            }
            // 其他类型（符号链接 / 硬链接 / 设备节点等）直接忽略
        }
        const uint64_t padded = ((size + 511) / 512) * 512;
        if (padded > data.size() - pos) break;
        pos += static_cast<size_t>(padded);
    }
    if (files == 0) {
        setError(error, "压缩包里没有可解压的文件");
        return -1;
    }
    return files;
}

} // namespace itsl3
