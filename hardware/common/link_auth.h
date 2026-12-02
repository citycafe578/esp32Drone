// 地面站 -> 飛機 的封包認證 (SipHash-2-4，64 位元標籤) 與防重放。
//
// 封包格式：  [ 原本的封包 body ][ counter: u32 LE ][ tag: u64 LE ]   (多 12 bytes)
//   tag = SipHash-2-4(key, body || counter)
//
// 純 C++，沒有 Arduino 依賴，所以可以在電腦上用 g++ 編譯並和 Python 版本互相比對 (見 apps/bridge/tests)。
// 地面站與飛機共用同一份檔案 (platformio.ini 用 -I../common)，金鑰在 link_key.h。
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "link_key.h"

namespace linkauth {

constexpr size_t kTrailer = 12;             // counter(4) + tag(8)
constexpr uint32_t kResyncMs = 1000;        // 超過這麼久沒收到合法封包，就當作新的連線階段重新同步
constexpr uint8_t kKey[16] = LINK_KEY_BYTES;

namespace detail {
inline uint64_t rotl(uint64_t x, int b) { return (x << b) | (x >> (64 - b)); }
inline uint64_t le64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}
inline void sipround(uint64_t &v0, uint64_t &v1, uint64_t &v2, uint64_t &v3) {
    v0 += v1; v1 = rotl(v1, 13); v1 ^= v0; v0 = rotl(v0, 32);
    v2 += v3; v3 = rotl(v3, 16); v3 ^= v2;
    v0 += v3; v3 = rotl(v3, 21); v3 ^= v0;
    v2 += v1; v1 = rotl(v1, 17); v1 ^= v2; v2 = rotl(v2, 32);
}
}  // namespace detail

inline uint64_t siphash24(const uint8_t key[16], const uint8_t *in, size_t len) {
    using namespace detail;
    uint64_t k0 = le64(key), k1 = le64(key + 8);
    uint64_t v0 = 0x736f6d6570736575ULL ^ k0, v1 = 0x646f72616e646f6dULL ^ k1;
    uint64_t v2 = 0x6c7967656e657261ULL ^ k0, v3 = 0x7465646279746573ULL ^ k1;
    const uint8_t *end = in + (len - (len % 8));
    uint64_t b = ((uint64_t) len) << 56;
    for (; in != end; in += 8) {
        uint64_t m = le64(in);
        v3 ^= m; sipround(v0, v1, v2, v3); sipround(v0, v1, v2, v3); v0 ^= m;
    }
    for (int i = (int) (len & 7) - 1; i >= 0; i--) b |= ((uint64_t) in[i]) << (8 * i);
    v3 ^= b; sipround(v0, v1, v2, v3); sipround(v0, v1, v2, v3); v0 ^= b;
    v2 ^= 0xff;
    sipround(v0, v1, v2, v3); sipround(v0, v1, v2, v3); sipround(v0, v1, v2, v3); sipround(v0, v1, v2, v3);
    return v0 ^ v1 ^ v2 ^ v3;
}

// 在 buf[0..bodyLen) 的 body 後面接上 counter 與 tag，回傳總長度。buf 至少要有 bodyLen + kTrailer 的空間。
inline size_t seal(uint8_t *buf, size_t bodyLen, uint32_t counter) {
    for (int i = 0; i < 4; i++) buf[bodyLen + i] = (uint8_t) (counter >> (8 * i));
    uint64_t tag = siphash24(kKey, buf, bodyLen + 4);
    for (int i = 0; i < 8; i++) buf[bodyLen + 4 + i] = (uint8_t) (tag >> (8 * i));
    return bodyLen + kTrailer;
}

// 驗證標籤。成功時回傳 true，並給出 body 長度與 counter。
inline bool open(const uint8_t *data, size_t len, size_t *bodyLen, uint32_t *counter) {
    if (len <= kTrailer) return false;
    size_t n = len - kTrailer;
    uint64_t want = siphash24(kKey, data, n + 4), got = 0;
    for (int i = 7; i >= 0; i--) got = (got << 8) | data[n + 4 + i];
    uint8_t diff = 0;                                   // 固定時間比對
    for (int i = 0; i < 8; i++) diff |= (uint8_t) ((want >> (8 * i)) ^ (got >> (8 * i)));
    if (diff) return false;
    uint32_t c = 0;
    for (int i = 3; i >= 0; i--) c = (c << 8) | data[n + i];
    *bodyLen = n;
    *counter = c;
    return true;
}

// 防重放：counter 必須比上一個合法封包大 (允許 32 位元迴繞)。
// 超過 kResyncMs 沒有合法封包 (開機後第一次、地面站重開機) 則視為新階段：呼叫端自行限制
// 此時只收哪一種封包 (飛機只收「一般控制、不帶指令」的保活封包)，然後再 accept() 建立新基準。
class ReplayGuard {
public:
    bool silent(uint32_t nowMs) const { return !have_ || (uint32_t) (nowMs - lastMs_) > kResyncMs; }
    bool fresh(uint32_t counter) const { return have_ && (int32_t) (counter - last_) > 0; }
    void accept(uint32_t counter, uint32_t nowMs) { have_ = true; last_ = counter; lastMs_ = nowMs; }
private:
    bool have_ = false;
    uint32_t last_ = 0, lastMs_ = 0;
};

}  // namespace linkauth
