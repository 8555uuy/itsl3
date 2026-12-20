#pragma once
#include <string>
#include <vector>

namespace itsl3 {

struct ByteRange {
    long long start = 0;
    long long end = 0; // 闭区间，包含 end 字节
};

/// 下载调度策略（借鉴 PCL2 下载引擎的公开行为）：
/// 1. 大文件单文件多线程：按 Range 分成多片并发下载，小文件整文件单线程；
/// 2. 首次下载失败后关闭多线程，自动降级为单线程重试；
/// 3. 多下载源测速排序，延迟低的优先，测速失败的排最后。
class DownloadScheduler {
public:
    /// 大文件分片：fileSize 未知（<=0）或小于 minPartSize * 2 时返回单个整文件分片。
    static std::vector<ByteRange> splitRanges(long long fileSize,
                                              long long minPartSize = 2LL * 1024 * 1024,
                                              int maxParts = 4);
    /// attempt 从 0 开始计数：仅首次尝试允许并发多线程。
    static bool allowMultiThread(int attempt);
    /// 重试等待时间：线性退避，封顶 4 秒。
    static int retryDelayMs(int attempt);
    /// 按延迟毫秒排序源下标；延迟 < 0 表示测速失败，排在最后；延迟相同保持原顺序。
    static std::vector<int> rankSources(const std::vector<long long>& latenciesMs);
    /// 用于展示的速率文本，例如 "1.25 MB/s"、"320 KB/s"、"0 B/s"。
    static std::string formatSpeed(long long bytesPerSecond);
    /// 文件级并发数范围：1–16，默认 6（延续 PCL2 式默认值）。
    static int clampParallelFiles(int value);
    /// 单文件分片数范围：1–8，默认 4；1 表示关闭分片并发。
    static int clampShardCount(int value);
    static constexpr int kDefaultParallelFiles = 6;
    static constexpr int kDefaultShardCount = 4;
};

} // namespace itsl3