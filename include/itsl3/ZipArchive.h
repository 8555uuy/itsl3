#pragma once
#include <string>
#include <utility>
#include <vector>

namespace itsl3 {

/// 内置 ZIP 解压（基于 miniz，不依赖系统 tar/unzip）：
/// 支持 stored / deflate 等 ZIP 2.0 常见压缩方式，校验 CRC32；
/// 拒绝绝对路径、盘符与 ".." 越界条目，避免解压到目标目录之外。
class ZipArchive {
public:
    /// 列出压缩包内的全部条目名（目录条目以 '/' 结尾）。
    static std::vector<std::string> entries(const std::string& zipPath, std::string* error = nullptr);

    /// 解压全部文件到 destDir；返回成功解压的文件数，打不开压缩包时返回 -1。
    /// 单个损坏条目会跳过并计入 error，不会中断其余条目。
    static int extractAll(const std::string& zipPath, const std::string& destDir, std::string* error = nullptr);

    /// 把单个条目解压到 destDir 下的同名相对路径（安全校验同 extractAll）。
    static bool extractEntry(const std::string& zipPath, const std::string& entryName,
                             const std::string& destDir, std::string* error = nullptr);

    /// 把目录下所有文件压缩进 zip；以 sourceDir 为根，文件按相对路径（'/' 分隔）作为条目名。
    /// sourceDir 本身不会成为条目前缀，空子目录不写入。任一文件添加失败即返回 false。
    static bool compressDirectory(const std::string& zipPath, const std::string& sourceDir,
                                  std::string* error = nullptr);

    /// 读取单个条目的原始字节内容（限制最大字节数防止超大条目撑爆内存）。
    static bool readEntry(const std::string& zipPath, const std::string& entryName,
                          std::string* outBytes, size_t maxBytes = 32 * 1024 * 1024,
                          std::string* error = nullptr);

    /// 将内存中的 {条目名, 原始字节} 列表写入一个新 ZIP 文件（覆盖同名文件）。
    static bool writeFiles(const std::string& zipPath,
                           const std::vector<std::pair<std::string, std::string>>& files,
                           std::string* error = nullptr);

    /// 条目名是否安全（相对路径、不含盘符、不以 '/' 或 '\\' 开头、无 ".." 段）。
    static bool isSafeEntryName(const std::string& name);
};

} // namespace itsl3
