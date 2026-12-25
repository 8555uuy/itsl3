#pragma once
#include <string>

namespace itsl3 {

struct LevelInfo {
    bool valid = false;
    std::string levelName;    // Data.LevelName（游戏内显示名）
    std::string versionName;  // Data.Version.Name（如 1.20.1）
    long long lastTimePlayed = 0; // Data.LastTimePlayed（Unix 毫秒）
};

class LevelDat {
public:
    /// 解析 Minecraft level.dat（支持 GZip 压缩的 NBT；损坏或结构异常时返回 valid=false）。
    static LevelInfo parseFile(const std::string& path);
    static LevelInfo parseBytes(const std::string& data); // 输入未压缩 NBT 字节，供测试使用
};

} // namespace itsl3
