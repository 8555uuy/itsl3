#include "itsl3/UpdateSignature.h"
#include <random>
#include <vector>

extern "C" {
#include "tweetnacl.h"
}

// TweetNaCl 依赖的随机源（仅签名/密钥生成会用到；本程序只做验证，
// 这里仍提供一个安全实现以免链接失败）
extern "C" void randombytes(unsigned char* buf, unsigned long long len) {
    static std::random_device rd;
    for (unsigned long long i = 0; i < len; ++i) buf[i] = static_cast<unsigned char>(rd());
}

namespace itsl3 {

bool verifyEd25519(const std::uint8_t* message, std::size_t messageLength,
                   const std::uint8_t* signature, const std::uint8_t* publicKey) {
    if (!message || !signature || !publicKey) return false;
    // TweetNaCl 验签输入为 sm = 签名 || 原文
    std::vector<unsigned char> sm(signature, signature + 64);
    sm.reserve(64 + messageLength);
    if (messageLength > 0 && message) sm.insert(sm.end(), message, message + messageLength);
    std::vector<unsigned char> m(sm.size());
    unsigned long long mlen = 0;
    return crypto_sign_open(m.data(), &mlen, sm.data(), static_cast<unsigned long long>(sm.size()), publicKey) == 0;
}

} // namespace itsl3
