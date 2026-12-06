#include "Luma/Input/Core/Guid.h"

#include <array>
#include <cstring>
#include <random>

namespace Luma::Input {

bool Guid::operator<(const Guid& o) const noexcept {
    return std::memcmp(bytes, o.bytes, 16) < 0;
}

Guid Guid::Generate() {
    // Thread-local PRNG seeded once per thread from the system entropy source.
    // Version-4 (random) layout: set the version and variant nibbles so the
    // string form is a well-formed UUIDv4.
    static thread_local std::mt19937_64 rng{std::random_device{}()};
    Guid g;
    u64 a = rng();
    u64 b = rng();
    std::memcpy(&g.bytes[0], &a, 8);
    std::memcpy(&g.bytes[8], &b, 8);
    g.bytes[6] = static_cast<u8>((g.bytes[6] & 0x0F) | 0x40);  // version 4
    g.bytes[8] = static_cast<u8>((g.bytes[8] & 0x3F) | 0x80);  // variant 1
    return g;
}

namespace {
char HexNibble(u8 v) {
    return static_cast<char>(v < 10 ? '0' + v : 'a' + (v - 10));
}
// Returns 0..15 for a hex digit, or 0xFF when `c` is not hex.
u8 HexValue(char c) {
    if (c >= '0' && c <= '9') return static_cast<u8>(c - '0');
    if (c >= 'a' && c <= 'f') return static_cast<u8>(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return static_cast<u8>(c - 'A' + 10);
    return 0xFF;
}
}  // namespace

std::string Guid::ToString() const {
    static constexpr int kDashAfter[] = {4, 6, 8, 10};  // byte offsets
    std::string out;
    out.reserve(36);
    for (int i = 0; i < 16; ++i) {
        for (int d : kDashAfter)
            if (i == d) out.push_back('-');
        out.push_back(HexNibble(static_cast<u8>(bytes[i] >> 4)));
        out.push_back(HexNibble(static_cast<u8>(bytes[i] & 0x0F)));
    }
    return out;
}

Guid Guid::FromString(std::string_view s) {
    Guid g;
    int byteIndex = 0;
    usize i = 0;
    while (i < s.size() && byteIndex < 16) {
        if (s[i] == '-') {
            ++i;
            continue;
        }
        if (i + 1 >= s.size()) return {};  // dangling nibble
        u8 hi = HexValue(s[i]);
        u8 lo = HexValue(s[i + 1]);
        if (hi == 0xFF || lo == 0xFF) return {};  // non-hex -> invalid
        g.bytes[byteIndex++] = static_cast<u8>((hi << 4) | lo);
        i += 2;
    }
    if (byteIndex != 16) return {};  // too few bytes
    // Reject trailing non-dash content.
    for (; i < s.size(); ++i)
        if (s[i] != '-') return {};
    return g;
}

Guid Guid::FromKey(std::string_view key) {
    // FNV-1a 64 over the key, expanded to 128 bits with a second mixed pass, so
    // the same key always yields the same guid on every machine.
    auto fnv = [](std::string_view data, u64 seed) {
        u64 h = seed;
        for (char c : data) {
            h ^= static_cast<u8>(c);
            h *= 0x100000001b3ull;
        }
        return h;
    };
    Guid g;
    u64 a = fnv(key, 0xcbf29ce484222325ull);
    u64 b = fnv(key, a ^ 0x9e3779b97f4a7c15ull);
    std::memcpy(&g.bytes[0], &a, 8);
    std::memcpy(&g.bytes[8], &b, 8);
    g.bytes[6] = static_cast<u8>((g.bytes[6] & 0x0F) | 0x40);
    g.bytes[8] = static_cast<u8>((g.bytes[8] & 0x3F) | 0x80);
    return g;
}

usize HashOf(const Guid& g) noexcept {
    u64 h = 0xcbf29ce484222325ull;
    for (u8 b : g.bytes) {
        h ^= b;
        h *= 0x100000001b3ull;
    }
    return static_cast<usize>(h);
}

}  // namespace Luma::Input
