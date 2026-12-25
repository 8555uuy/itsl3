#include "itsl3/LevelDat.h"
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>
#include "miniz.h"

namespace itsl3 {
namespace {

class Reader {
public:
    explicit Reader(const std::string& bytes) : m_data(reinterpret_cast<const uint8_t*>(bytes.data())), m_size(bytes.size()) {}

    bool readU8(uint8_t* out) { return take(out, 1); }
    bool readU16(uint16_t* out) {
        uint8_t b[2];
        if (!take(b, 2)) return false;
        *out = static_cast<uint16_t>((b[0] << 8) | b[1]);
        return true;
    }
    bool readI32(int32_t* out) {
        uint8_t b[4];
        if (!take(b, 4)) return false;
        *out = static_cast<int32_t>((uint32_t(b[0]) << 24) | (uint32_t(b[1]) << 16) | (uint32_t(b[2]) << 8) | uint32_t(b[3]));
        return true;
    }
    bool readI64(int64_t* out) {
        uint8_t b[8];
        if (!take(b, 8)) return false;
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v = (v << 8) | b[i];
        *out = static_cast<int64_t>(v);
        return true;
    }
    bool readString(std::string* out) {
        uint16_t len = 0;
        if (!readU16(&len)) return false;
        if (m_pos + len > m_size) return false;
        out->assign(reinterpret_cast<const char*>(m_data + m_pos), len);
        m_pos += len;
        return true;
    }

    // 读取一个 tag 的 payload；如果在关注层级，顺带收集 LevelName / Version.Name / LastTimePlayed
    bool readPayload(uint8_t tag, int depth, LevelInfo& info, const std::string& parentPath) {
        if (depth > 24) return false;
        switch (tag) {
        case 1: { int8_t v; return take(&v, 1); }
        case 2: { uint16_t v; return readU16(&v); }
        case 3: { int32_t v; return readI32(&v); }
        case 4: {
            int64_t v;
            if (!readI64(&v)) return false;
            if (parentPath == "Data.LastTimePlayed" || parentPath == "LastTimePlayed") info.lastTimePlayed = v;
            return true;
        }
        case 5: return m_pos + 4 <= m_size ? (m_pos += 4, true) : false;
        case 6: return m_pos + 8 <= m_size ? (m_pos += 8, true) : false;
        case 7: {
            int32_t n;
            if (!readI32(&n) || n < 0) return false;
            return skip(static_cast<size_t>(n));
        }
        case 8: {
            std::string s;
            if (!readString(&s)) return false;
            if (parentPath == "Data.LevelName" || parentPath == "LevelName") { info.levelName = s; info.valid = true; }
            else if (parentPath == "Data.Version.Name" || parentPath == "Version.Name") info.versionName = s;
            return true;
        }
        case 9: {
            uint8_t childType;
            int32_t n;
            if (!readU8(&childType) || !readI32(&n) || n < 0) return false;
            for (int32_t i = 0; i < n; ++i) {
                if (!readPayload(childType, depth + 1, info, parentPath + "[]")) return false;
            }
            return true;
        }
        case 10: {
            while (true) {
                uint8_t childTag;
                if (!readU8(&childTag)) return false;
                if (childTag == 0) return true;
                std::string name;
                if (!readString(&name)) return false;
                const std::string childPath = parentPath.empty() ? name : parentPath + "." + name;
                if (!readPayload(childTag, depth + 1, info, childPath)) return false;
            }
        }
        case 11: {
            int32_t n;
            if (!readI32(&n) || n < 0) return false;
            return skip(static_cast<size_t>(n) * 4);
        }
        case 12: {
            int32_t n;
            if (!readI32(&n) || n < 0) return false;
            return skip(static_cast<size_t>(n) * 8);
        }
        default: return false;
        }
    }

private:
    bool take(const void* out, size_t n) {
        if (m_pos + n > m_size) return false;
        if (out && n) std::memcpy(const_cast<void*>(out), m_data + m_pos, n);
        m_pos += n;
        return true;
    }
    bool skip(size_t n) { return take(nullptr, n); }

    const uint8_t* m_data;
    size_t m_size;
    size_t m_pos = 0;
};

std::string gunzip(const std::string& raw, bool* ok) {
    *ok = false;
    if (raw.size() < 18) return {};
    const auto u8 = [&raw](size_t i) { return static_cast<uint8_t>(raw[i]); };
    if (u8(0) != 0x1f || u8(1) != 0x8b || u8(2) != 8) return raw; // 非 gzip 时按裸 NBT 尝试
    const uint8_t flags = u8(3);
    size_t offset = 10;
    if (flags & 0x04) { // FEXTRA
        if (offset + 2 > raw.size()) return {};
        const size_t len = u8(offset) | (u8(offset + 1) << 8);
        offset += 2 + len;
    }
    auto skipZero = [&]() {
        while (offset < raw.size()) {
            if (u8(offset++) == 0) return true;
        }
        return false;
    };
    if (flags & 0x08) { if (!skipZero()) return {}; } // FNAME
    if (flags & 0x10) { if (!skipZero()) return {}; } // FCOMMENT
    if (flags & 0x02) offset += 2;                    // FHCRC
    if (offset >= raw.size() - 8) return {};

    mz_stream stream{};
    if (mz_inflateInit2(&stream, -MZ_DEFAULT_WINDOW_BITS) != MZ_OK) return {};
    stream.next_in = reinterpret_cast<const unsigned char*>(raw.data() + offset);
    stream.avail_in = static_cast<unsigned int>(raw.size() - offset);
    std::string out;
    out.resize(64 * 1024);
    size_t written = 0;
    int ret = MZ_OK;
    while (ret == MZ_OK || ret == MZ_BUF_ERROR) {
        if (written == out.size()) {
            if (out.size() >= 32 * 1024 * 1024) break;
            out.resize(out.size() * 2);
        }
        stream.next_out = reinterpret_cast<unsigned char*>(&out[written]);
        stream.avail_out = static_cast<unsigned int>(out.size() - written);
        const size_t before = stream.avail_out;
        ret = mz_inflate(&stream, MZ_NO_FLUSH);
        const size_t produced = before - stream.avail_out;
        written += produced;
        if (ret == MZ_BUF_ERROR && produced == 0) break;
    }
    mz_inflateEnd(&stream);
    if (ret != MZ_STREAM_END) return {};
    out.resize(written);
    *ok = true;
    return out;
}

} // namespace

LevelInfo LevelDat::parseBytes(const std::string& nbtBytes) {
    LevelInfo info;
    Reader reader(nbtBytes);
    uint8_t rootTag = 0;
    if (!reader.readU8(&rootTag) || rootTag != 10) return info;
    std::string rootName;
    if (!reader.readString(&rootName)) return info;
    reader.readPayload(rootTag, 0, info, "");
    return info;
}

LevelInfo LevelDat::parseFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    bool ok = false;
    const std::string nbt = gunzip(raw, &ok);
    if (!ok || nbt.empty()) return {};
    return parseBytes(nbt);
}

} // namespace itsl3
