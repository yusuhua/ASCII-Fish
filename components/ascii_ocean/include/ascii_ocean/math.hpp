/**
 * @file math.hpp
 * @brief Pure-integer fixed-point math, PRNG, and coordinate hashing for `ascii_ocean`.
 *
 * Zero floating-point math, zero heap allocation, zero OS dependencies.
 */

#ifndef ASCII_OCEAN_MATH_HPP
#define ASCII_OCEAN_MATH_HPP

#include <cstdint>

namespace ascii_ocean {

constexpr int32_t abs_i32(int32_t v) { return (v < 0) ? -v : v; }
constexpr int64_t abs_i64(int64_t v) { return (v < 0) ? -v : v; }
constexpr int32_t min_i32(int32_t a, int32_t b) { return (a < b) ? a : b; }
constexpr int32_t max_i32(int32_t a, int32_t b) { return (a > b) ? a : b; }

constexpr int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi) {
  return (v < lo) ? lo : ((v > hi) ? hi : v);
}

constexpr int16_t clamp_i16(int32_t v, int32_t lo, int32_t hi) {
  return static_cast<int16_t>(clamp_i32(v, lo, hi));
}

constexpr int8_t clamp_i8(int32_t v, int32_t lo, int32_t hi) {
  return static_cast<int8_t>(clamp_i32(v, lo, hi));
}

constexpr uint8_t clamp_u8(int32_t v) {
  return static_cast<uint8_t>((v < 0) ? 0 : ((v > 255) ? 255 : v));
}

inline constexpr int16_t kSin64[64] = {
    0,    25,   50,   74,   98,   121,  142,  162,  181,  198,  213,  226,
    237,  245,  251,  255,  256,  255,  251,  245,  237,  226,  213,  198,
    181,  162,  142,  121,  98,   74,   50,   25,   0,    -25,  -50,  -74,
    -98,  -121, -142, -162, -181, -198, -213, -226, -237, -245, -251, -255,
    -256, -255, -251, -245, -237, -226, -213, -198, -181, -162, -142, -121,
    -98,  -74,  -50,  -25,
};

constexpr int16_t sin64_q8(int32_t idx) { return kSin64[idx & 63]; }
constexpr int16_t cos64_q8(int32_t idx) { return kSin64[(idx + 16) & 63]; }

constexpr int32_t atan2_64(int32_t dy, int32_t dx) {
  if (dx == 0 && dy == 0) return 0;
  const int64_t adx = abs_i64(dx);
  const int64_t ady = abs_i64(dy);
  int32_t oct_ang = 0;
  if (adx >= ady) {
    oct_ang = static_cast<int32_t>((ady * 8) / (adx > 0 ? adx : 1));
  } else {
    oct_ang = 16 - static_cast<int32_t>((adx * 8) / (ady > 0 ? ady : 1));
  }
  if (dx >= 0 && dy >= 0) return oct_ang & 63;
  if (dx < 0 && dy >= 0) return (32 - oct_ang) & 63;
  if (dx < 0 && dy < 0) return (32 + oct_ang) & 63;
  return (64 - oct_ang) & 63;
}

constexpr uint8_t cell_coord_hash(int32_t x, int32_t y) {
  uint32_t h = static_cast<uint32_t>(x) * 374761393u +
               static_cast<uint32_t>(y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return static_cast<uint8_t>(h >> 24);
}

struct XorShift32 {
  uint32_t state = 0xA51C3F15u;

  void seed(uint32_t s) { state = (s != 0u) ? s : 0xA51C3F15u; }

  uint32_t next() {
    uint32_t x = state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return x;
  }

  uint32_t next_bound(uint32_t bound) {
    return (bound <= 1u) ? 0u : (next() % bound);
  }

  int32_t next_range(int32_t lo, int32_t hi) {
    if (hi <= lo) return lo;
    const uint32_t span = static_cast<uint32_t>(hi - lo) + 1u;
    return lo + static_cast<int32_t>(next_bound(span));
  }
};

} // namespace ascii_ocean

#endif /* ASCII_OCEAN_MATH_HPP */
