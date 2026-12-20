#pragma once
#include <cstddef>
#include <cstdint>
namespace itsl3 {

/// Ed25519 签名验证（TweetNaCl 实现更新包来源校验）。
/// signature 为 64 字节 detached 签名，publicKey 为 32 字节公钥。
bool verifyEd25519(const std::uint8_t* message, std::size_t messageLength,
                   const std::uint8_t* signature, const std::uint8_t* publicKey);

} // namespace itsl3
