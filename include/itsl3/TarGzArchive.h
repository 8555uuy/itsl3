#pragma once
#include <string>

namespace itsl3 {

/// 内置 .tar.gz 解压（基于 miniz，不依赖系统 tar/gzip）：
/// 仅支持 gzip 单成员 + ustar/GNU tar 常规文件与目录；
/// 拒绝绝对路径、盘符与 ".." 越界条目，避免解压到目标目录之外。
class TarGzArchive {
public:
    /// 解压全部条目到 destDir；返回成功写出的文件数，打不开/损坏时返回 -1 并填充 error。
    static int extractAll(const std::string& archivePath, const std::string& destDir, std::string* error = nullptr);

    /// 条目名是否安全（相对路径、不含盘符、不以 '/' 或 '\\' 开头、无 ".." 段）。
    static bool isSafeEntryName(const std::string& name);
};

} // namespace itsl3
