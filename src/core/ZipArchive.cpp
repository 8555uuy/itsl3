#include "itsl3/ZipArchive.h"
#include <algorithm>
#include <filesystem>
#include <miniz.h>

namespace itsl3 {
namespace {

std::string normalizeName(std::string name) {
    std::replace(name.begin(), name.end(), '\\', '/');
    return name;
}

bool isDirectoryEntry(const std::string& name) {
    return !name.empty() && name.back() == '/';
}

void setError(std::string* error, const std::string& message) {
    if (error) *error = message;
}

bool extractOne(mz_zip_archive* archive, mz_uint index, const std::string& destDir,
                const std::string& rawName, std::string* error) {
    const std::string name = normalizeName(rawName);
    if (!ZipArchive::isSafeEntryName(name)) {
        setError(error, "拒绝不安全的条目路径：" + rawName);
        return false;
    }
    const std::filesystem::path relative(name);
    const std::filesystem::path target = std::filesystem::path(destDir) / relative;
    std::error_code ec;
    if (isDirectoryEntry(name)) {
        std::filesystem::create_directories(target, ec);
        return true;
    }
    std::filesystem::create_directories(target.parent_path(), ec);
    if (!mz_zip_reader_extract_to_file(archive, index, target.string().c_str(), 0)) {
        setError(error, "解压条目失败：" + rawName);
        return false;
    }
    return true;
}

} // namespace

bool ZipArchive::isSafeEntryName(const std::string& rawName) {
    const std::string name = normalizeName(rawName);
    if (name.empty() || name.front() == '/') return false;
    if (name.size() >= 2 && name[1] == ':') return false; // 盘符
    size_t start = 0;
    while (start <= name.size()) {
        const size_t slash = name.find('/', start);
        const std::string part = name.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (part == "..") return false;
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return true;
}

std::vector<std::string> ZipArchive::entries(const std::string& zipPath, std::string* error) {
    std::vector<std::string> result;
    mz_zip_archive archive{};
    if (!mz_zip_reader_init_file(&archive, zipPath.c_str(), 0)) {
        setError(error, "无法打开压缩包：" + zipPath);
        return result;
    }
    const mz_uint count = mz_zip_reader_get_num_files(&archive);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&archive, i, &stat)) continue;
        result.emplace_back(stat.m_filename);
    }
    mz_zip_reader_end(&archive);
    return result;
}

int ZipArchive::extractAll(const std::string& zipPath, const std::string& destDir, std::string* error) {
    mz_zip_archive archive{};
    if (!mz_zip_reader_init_file(&archive, zipPath.c_str(), 0)) {
        setError(error, "无法打开压缩包：" + zipPath);
        return -1;
    }
    int extracted = 0;
    const mz_uint count = mz_zip_reader_get_num_files(&archive);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&archive, i, &stat)) continue;
        std::string entryError;
        if (!extractOne(&archive, i, destDir, stat.m_filename, &entryError)) {
            setError(error, entryError);
            continue;
        }
        if (!isDirectoryEntry(normalizeName(stat.m_filename))) ++extracted;
    }
    mz_zip_reader_end(&archive);
    return extracted;
}

bool ZipArchive::extractEntry(const std::string& zipPath, const std::string& entryName,
                              const std::string& destDir, std::string* error) {
    mz_zip_archive archive{};
    if (!mz_zip_reader_init_file(&archive, zipPath.c_str(), 0)) {
        setError(error, "无法打开压缩包：" + zipPath);
        return false;
    }
    const int index = mz_zip_reader_locate_file(&archive, normalizeName(entryName).c_str(), nullptr, 0);
    if (index < 0) {
        setError(error, "压缩包中不存在条目：" + entryName);
        mz_zip_reader_end(&archive);
        return false;
    }
    const bool ok = extractOne(&archive, static_cast<mz_uint>(index), destDir, entryName, error);
    mz_zip_reader_end(&archive);
    return ok;
}

} // namespace itsl3
