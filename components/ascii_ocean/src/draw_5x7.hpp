/**
 * @file draw_5x7.hpp
 * @brief Pure-integer RGB565 helpers, Gamma-2.2 additive glow lift, 5x7 font & palettes.
 */

#ifndef ASCII_OCEAN_DRAW_5X7_HPP
#define ASCII_OCEAN_DRAW_5X7_HPP

#include <cstdint>

#include "ascii_ocean/math.hpp"
#include "ascii_ocean/types.hpp"

namespace ascii_ocean::detail {

constexpr uint16_t pack_rgb565(uint8_t r, uint8_t g, uint8_t b, bool big_endian) {
  const uint16_t v = static_cast<uint16_t>(
      ((static_cast<uint16_t>(r) & 0xF8u) << 8) |
      ((static_cast<uint16_t>(g) & 0xFCu) << 3) |
      (static_cast<uint16_t>(b) >> 3));
  return big_endian
             ? static_cast<uint16_t>((v >> 8) | ((v & 0xFFu) << 8))
             : v;
}

inline void unpack_rgb565(uint16_t raw, bool big_endian,
                          uint8_t& r, uint8_t& g, uint8_t& b) {
  const uint16_t v = big_endian
                         ? static_cast<uint16_t>((raw >> 8) | ((raw & 0xFFu) << 8))
                         : raw;
  const uint8_t r5 = static_cast<uint8_t>((v >> 11) & 0x1Fu);
  const uint8_t g6 = static_cast<uint8_t>((v >> 5) & 0x3Fu);
  const uint8_t b5 = static_cast<uint8_t>(v & 0x1Fu);
  r = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
  g = static_cast<uint8_t>((g6 << 2) | (g6 >> 4));
  b = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
}

inline uint16_t blend_additive_lift(uint16_t bg_px, uint8_t add_r, uint8_t add_g,
                                    uint8_t add_b, bool big_endian) {
  if (bg_px == 0u) {
    return pack_rgb565(add_r, add_g, add_b, big_endian);
  }
  uint8_t br = 0u, bg = 0u, bb = 0u;
  unpack_rgb565(bg_px, big_endian, br, bg, bb);
  const uint8_t nr = clamp_u8(static_cast<int32_t>(br) + (static_cast<int32_t>(add_r) * 3) / 4);
  const uint8_t ng = clamp_u8(static_cast<int32_t>(bg) + (static_cast<int32_t>(add_g) * 3) / 4);
  const uint8_t nb = clamp_u8(static_cast<int32_t>(bb) + (static_cast<int32_t>(add_b) * 3) / 4);
  return pack_rgb565(nr, ng, nb, big_endian);
}

inline void plot_clip(const StripRect& sr, uint16_t* dst,
                      int32_t px, int32_t py, uint16_t col) {
  if (px < sr.x0_px || px >= sr.x0_px + sr.span_w_px) return;
  if (py < sr.y0_px || py >= sr.y0_px + sr.strip_h_px) return;
  dst[(py - sr.y0_px) * sr.span_w_px + (px - sr.x0_px)] = col;
}

inline void plot_additive_clip(const StripRect& sr, uint16_t* dst,
                               int32_t px, int32_t py,
                               uint8_t r, uint8_t g, uint8_t b, bool be) {
  if (px < sr.x0_px || px >= sr.x0_px + sr.span_w_px) return;
  if (py < sr.y0_px || py >= sr.y0_px + sr.strip_h_px) return;
  uint16_t& slot = dst[(py - sr.y0_px) * sr.span_w_px + (px - sr.x0_px)];
  slot = blend_additive_lift(slot, r, g, b, be);
}

inline void fill_rect_clip(const StripRect& sr, uint16_t* dst,
                           int32_t x, int32_t y, int32_t w, int32_t h, uint16_t col) {
  const int32_t x0 = max_i32(x, sr.x0_px);
  const int32_t x1 = min_i32(x + w - 1, sr.x0_px + sr.span_w_px - 1);
  const int32_t y0 = max_i32(y, sr.y0_px);
  const int32_t y1 = min_i32(y + h - 1, sr.y0_px + sr.strip_h_px - 1);
  if (x0 > x1 || y0 > y1) return;
  for (int32_t py = y0; py <= y1; ++py) {
    uint16_t* row = &dst[(py - sr.y0_px) * sr.span_w_px];
    for (int32_t px = x0; px <= x1; ++px) {
      row[px - sr.x0_px] = col;
    }
  }
}

struct Glyph5x7 {
  uint8_t rows[7];
};

inline Glyph5x7 get_glyph_5x7(char c) {
  switch (c) {
    case '>': return {{0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08}};
    case '<': return {{0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}};
    case '(': return {{0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}};
    case ')': return {{0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}};
    case '{': return {{0x02, 0x04, 0x04, 0x08, 0x04, 0x04, 0x02}};
    case '}': return {{0x08, 0x04, 0x04, 0x02, 0x04, 0x04, 0x08}};
    case 'o': return {{0x00, 0x00, 0x0E, 0x11, 0x11, 0x0E, 0x00}};
    case 'O': return {{0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}};
    case 'c': return {{0x00, 0x00, 0x0E, 0x10, 0x10, 0x0E, 0x00}};
    case 'v': return {{0x00, 0x11, 0x0A, 0x04, 0x00, 0x00, 0x00}};
    case 'w': return {{0x00, 0x00, 0x11, 0x15, 0x15, 0x0A, 0x00}};
    case 'x': return {{0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x00}};
    case 'm': return {{0x00, 0x00, 0x1A, 0x15, 0x15, 0x11, 0x00}};
    case 'u': return {{0x00, 0x00, 0x11, 0x11, 0x11, 0x0F, 0x00}};
    case 'n': return {{0x00, 0x00, 0x16, 0x19, 0x11, 0x11, 0x00}};
    case 'h': return {{0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x00}};
    case '^': return {{0x00, 0x00, 0x00, 0x04, 0x0A, 0x11, 0x00}};
    case '~': return {{0x00, 0x00, 0x00, 0x08, 0x15, 0x02, 0x00}};
    case '-': return {{0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}};
    case '=': return {{0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}};
    case '_': return {{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}};
    case '/': return {{0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10}};
    case '\\': return {{0x10, 0x08, 0x08, 0x04, 0x02, 0x02, 0x01}};
    case '|': return {{0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}};
    case '`': return {{0x10, 0x08, 0x04, 0x00, 0x00, 0x00, 0x00}};
    case '\'': return {{0x01, 0x02, 0x04, 0x00, 0x00, 0x00, 0x00}};
    case '.': return {{0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00}};
    case ',': return {{0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08}};
    case ':': return {{0x00, 0x00, 0x04, 0x00, 0x00, 0x04, 0x00}};
    case '*': return {{0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00}};
    case '+': return {{0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}};
    case '@': return {{0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E}};
    default:  return {{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}};
  }
}

inline void draw_glyph_5x7(const StripRect& sr, uint16_t* dst,
                           int32_t x0, int32_t y0, char c,
                           int32_t scale, uint16_t col) {
  if (c == ' ' || scale <= 0) return;
  const Glyph5x7 g = get_glyph_5x7(c);
  for (int32_t r = 0; r < 7; ++r) {
    const uint8_t bits = g.rows[r];
    if (bits == 0u) continue;
    for (int32_t col_i = 0; col_i < 5; ++col_i) {
      if ((bits & (0x10u >> col_i)) != 0u) {
        fill_rect_clip(sr, dst, x0 + col_i * scale, y0 + r * scale, scale, scale, col);
      }
    }
  }
}

inline void bake_ascii_ocean_palette(bool big_endian, uint16_t out[12]) {
  static constexpr uint8_t kRaw[12][3] = {
      {116, 248, 255}, // 0: bright aqua
      {56, 196, 224},  // 1: soft secondary aqua
      {112, 255, 168}, // 2: healthy kelp bright tip
      {54, 208, 128},  // 3: healthy kelp stem
      {255, 224, 92},  // 4: overgrown kelp amber
      {255, 142, 70},  // 5: overgrown kelp tangled top '*'
      {240, 204, 134}, // 6: warm seabed gravel & shells
      {255, 92, 186},  // 7: accent pink
      {154, 252, 114}, // 8: vibrant mint
      {198, 142, 92},  // 9: warm sand tone
      {176, 196, 222}, // 10: cool slate
      {132, 188, 232}, // 11: light sky blue
  };
  for (int i = 0; i < 12; ++i) {
    out[i] = pack_rgb565(kRaw[i][0], kRaw[i][1], kRaw[i][2], big_endian);
  }
}

void bake_all_species_palettes(bool big_endian,
                               uint16_t out[static_cast<size_t>(SpeciesId::kCount)][16]);

DirtyHalfExtents fish_dirty_extents(const FishVisual& vis);

void draw_fish_strip(const StripRect& sr, int32_t anchor_x_px, int32_t anchor_y_px,
                     const FishVisual& vis, const uint16_t species_pal[16],
                     uint32_t tick, bool big_endian, uint16_t* dst);

void draw_glow_bubble(const StripRect& sr, int32_t cx_px, int32_t cy_px,
                      uint8_t size_tier, bool big_endian, uint16_t* dst);

void draw_munch_popup(const StripRect& sr, int32_t cx_px, int32_t cy_px,
                      uint8_t life_rem, bool big_endian, uint16_t* dst);

} // namespace ascii_ocean::detail

#endif /* ASCII_OCEAN_DRAW_5X7_HPP */
