#include "itsl3/DownloadScheduler.h"
#include <algorithm>
#include <cstdio>
#include <numeric>
#include <string>

namespace itsl3 {

std::vector<ByteRange> DownloadScheduler::splitRanges(long long fileSize, long long minPartSize, int maxParts) {
    if (fileSize <= 0) return {};
    if (maxParts <= 1 || minPartSize <= 0 || fileSize < minPartSize * 2) {
        return {{0, fileSize - 1}};
    }
    int parts = static_cast<int>(std::min<long long>(maxParts, fileSize / minPartSize));
    parts = std::max(1, parts);
    const long long partSize = (fileSize + parts - 1) / parts; // 向上取整，保证覆盖完整文件
    std::vector<ByteRange> ranges;
    for (long long start = 0; start < fileSize; start += partSize) {
        ranges.push_back({start, std::min(fileSize, start + partSize) - 1});
    }
    return ranges;
}

bool DownloadScheduler::allowMultiThread(int attempt) {
    return attempt <= 0;
}

int DownloadScheduler::retryDelayMs(int attempt) {
    return std::min(4000, 500 * (std::max(0, attempt) + 1));
}

std::vector<int> DownloadScheduler::rankSources(const std::vector<long long>& latenciesMs) {
    std::vector<int> order(latenciesMs.size());
    std::iota(order.begin(), order.end(), 0);
    const long long kFailed = 1LL << 60;
    std::stable_sort(order.begin(), order.end(), [&latenciesMs, kFailed](int a, int b) {
        const long long la = latenciesMs[a] < 0 ? kFailed : latenciesMs[a];
        const long long lb = latenciesMs[b] < 0 ? kFailed : latenciesMs[b];
        return la < lb;
    });
    return order;
}

std::string DownloadScheduler::formatSpeed(long long bytesPerSecond) {
    if (bytesPerSecond <= 0) return "0 B/s";
    char buffer[64];
    if (bytesPerSecond >= 1024LL * 1024) {
        std::snprintf(buffer, sizeof(buffer), "%.2f MB/s", static_cast<double>(bytesPerSecond) / (1024.0 * 1024.0));
    } else if (bytesPerSecond >= 1024) {
        std::snprintf(buffer, sizeof(buffer), "%.1f KB/s", static_cast<double>(bytesPerSecond) / 1024.0);
    } else {
        std::snprintf(buffer, sizeof(buffer), "%lld B/s", bytesPerSecond);
    }
    return buffer;
}

int DownloadScheduler::clampParallelFiles(int value) {
    return std::max(1, std::min(16, value));
}

int DownloadScheduler::clampShardCount(int value) {
    return std::max(1, std::min(8, value));
}

} // namespace itsl3