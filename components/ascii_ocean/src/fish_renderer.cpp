/**
 * @file fish_renderer.cpp
 * @brief Luminous `><(((o>` glow fish, 4 multi-stage ASCII species, glow bubbles, and `*munch*`.
 */

#include "draw_5x7.hpp"

namespace ascii_ocean::detail {
namespace {

struct Rgb8 {
  uint8_t r;
  uint8_t g;
  uint8_t b;
};

// 12-step 0.25Hz Gamma-2.2 prism-visible cyan breathing halo LUT
static constexpr Rgb8 kOrthHalo[12] = {
    {24, 152, 184}, {26, 158, 190}, {30, 170, 202}, {35, 184, 216},
    {38, 194, 226}, {40, 200, 232}, {40, 200, 232}, {38, 194, 226},
    {35, 184, 216}, {30, 170, 202}, {26, 158, 190}, {24, 152, 184},
};

static constexpr Rgb8 kDiagHalo[12] = {
    {16, 104, 128}, {17, 109, 134}, {19, 118, 144}, {21, 130, 158},
    {23, 139, 169}, {24, 144, 176}, {24, 144, 176}, {23, 139, 169},
    {21, 130, 158}, {19, 118, 144}, {17, 109, 134}, {16, 104, 128},
};

struct Glyph7x9 {
  uint8_t rows[9];
};

inline Glyph7x9 glow_glyph_7x9(char c) {
  switch (c) {
    case '>': return {{0x00u, 0x10u, 0x08u, 0x04u, 0x02u, 0x04u, 0x08u, 0x10u, 0x00u}};
    case '<': return {{0x00u, 0x04u, 0x08u, 0x10u, 0x20u, 0x10u, 0x08u, 0x04u, 0x00u}};
    case '(': return {{0x04u, 0x08u, 0x10u, 0x10u, 0x10u, 0x10u, 0x10u, 0x08u, 0x04u}};
    case ')': return {{0x10u, 0x08u, 0x04u, 0x04u, 0x04u, 0x04u, 0x04u, 0x08u, 0x10u}};
    case 'o': return {{0x00u, 0x00u, 0x1Cu, 0x22u, 0x22u, 0x22u, 0x1Cu, 0x00u, 0x00u}};
    case '-': return {{0x00u, 0x00u, 0x00u, 0x00u, 0x3Eu, 0x00u, 0x00u, 0x00u, 0x00u}};
    default:  return {{0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u}};
  }
}

static constexpr uint8_t kPalGlow[16][3] = {
    {0, 0, 0},       {14, 52, 82},    {64, 242, 255},  {132, 252, 255},
    {214, 255, 255}, {28, 184, 224},  {18, 28, 56},    {255, 255, 255},
    {96, 248, 255},  {18, 128, 172},  {82, 232, 255},  {188, 255, 255},
    {48, 212, 244},  {160, 254, 255}, {20, 96, 138},   {236, 255, 255},
};

static constexpr uint8_t kPalGoldfish[16][3] = {
    {0, 0, 0},       {68, 50, 20},    {255, 192, 8},   {255, 213, 87},
    {255, 232, 163}, {204, 153, 12},  {28, 24, 24},    {255, 250, 224},
    {255, 236, 150}, {184, 132, 14},  {242, 156, 22},  {246, 250, 255},
    {208, 222, 242}, {255, 224, 112}, {78, 60, 22},    {249, 226, 158},
};

static constexpr uint8_t kPalClownfish[16][3] = {
    {0, 0, 0},       {28, 30, 36},    {236, 58, 22},   {248, 114, 34},
    {252, 254, 255}, {182, 24, 24},   {22, 24, 28},    {255, 255, 255},
    {255, 246, 232}, {152, 20, 22},   {190, 204, 212}, {255, 234, 188},
    {124, 28, 24},   {255, 146, 52},  {255, 186, 84},  {232, 242, 248},
};

static constexpr uint8_t kPalBass[16][3] = {
    {0, 0, 0},       {28, 44, 38},    {143, 172, 126}, {199, 208, 141},
    {220, 224, 154}, {122, 132, 89},  {36, 48, 36},    {250, 255, 219},
    {228, 240, 166}, {65, 80, 64},    {166, 174, 121}, {238, 246, 204},
    {98, 114, 84},   {182, 206, 134}, {238, 235, 166}, {142, 154, 112},
};

static constexpr uint8_t kPalFlyingFish[16][3] = {
    {0, 0, 0},       {52, 28, 78},    {72, 138, 212},  {127, 162, 228},
    {189, 198, 244}, {224, 208, 240}, {24, 24, 42},    {254, 254, 255},
    {255, 236, 252}, {42, 62, 118},   {204, 184, 212}, {240, 248, 255},
    {92, 154, 228},  {74, 132, 204},  {106, 87, 156},  {255, 232, 250},
};

constexpr int32_t kAsciiScale  = 2;
constexpr int32_t kAsciiPitchX = 11;
constexpr int32_t kAsciiPitchY = 14;

constexpr char mirror_ascii_char(char c) {
  switch (c) {
    case '>': return '<';
    case '<': return '>';
    case '(': return ')';
    case ')': return '(';
    case '{': return '}';
    case '}': return '{';
    case '/': return '\\';
    case '\\': return '/';
    case '`': return '\'';
    case '\'': return '`';
    default: return c;
  }
}

struct AsciiCanvas {
  uint8_t rows = 0u;
  uint8_t cols = 0u;
  char    ch[3][12]{};
  uint8_t pal[3][12]{};
};

void write_row(AsciiCanvas& out, uint8_t r, const char* chars,
               const uint8_t* pals, uint8_t n, bool flip_x) {
  for (uint8_t i = 0u; i < n; ++i) {
    const uint8_t di = flip_x ? static_cast<uint8_t>(n - 1u - i) : i;
    out.ch[r][di]  = flip_x ? mirror_ascii_char(chars[i]) : chars[i];
    out.pal[r][di] = pals[i];
  }
}

void build_ascii_species(const FishVisual& vis, AsciiCanvas& out) {
  const bool flip_x = (vis.facing_x < 0);
  const bool wag = ((vis.anim_frame & 1u) != 0u);
  const char eye = vis.blinking ? '-' : 'o';
  const char mouth = vis.biting ? '<' : '>';

  switch (vis.species) {
    case SpeciesId::kGoldfish: {
      if (vis.stage == LifeStage::kFry) {
        out.rows = 1u; out.cols = 5u;
        const char r0[5] = {wag ? '}' : '>', '(', '(', eye, mouth};
        const uint8_t p0[5] = {5u, 2u, 3u, 7u, 3u};
        write_row(out, 0u, r0, p0, 5u, flip_x);
      } else if (vis.stage == LifeStage::kElder) {
        out.rows = 3u; out.cols = 10u;
        const char r0[10] = {wag ? ' ' : '~', wag ? '~' : '\\', ' ', '_', '_', '^', '^', '_', '_', ' '};
        const uint8_t p0[10] = {11u, 11u, 0u, 3u, 3u, 11u, 4u, 3u, 3u, 0u};
        const char r1[10] = {' ', wag ? '}' : '>', '=', '(', '(', '(', '(', '(', eye, mouth};
        const uint8_t p1[10] = {0u, 11u, 5u, 2u, 2u, 3u, 4u, 3u, 7u, 3u};
        const char r2[10] = {wag ? ' ' : '~', wag ? '~' : '/', ' ', '`', '-', 'v', '-', '-', '\'', ' '};
        const uint8_t p2[10] = {11u, 11u, 0u, 5u, 4u, 5u, 4u, 4u, 5u, 0u};
        write_row(out, 0u, r0, p0, 10u, flip_x);
        write_row(out, 1u, r1, p1, 10u, flip_x);
        write_row(out, 2u, r2, p2, 10u, flip_x);
      } else {
        out.rows = 3u; out.cols = 8u;
        const char r0[8] = {wag ? '~' : '\\', ' ', '_', '^', '_', '_', ' ', ' '};
        const uint8_t p0[8] = {5u, 0u, 3u, 4u, 3u, 3u, 0u, 0u};
        const char r1[8] = {' ', wag ? '}' : '>', '(', '(', '(', '(', eye, mouth};
        const uint8_t p1[8] = {0u, 5u, 2u, 2u, 3u, 3u, 7u, 3u};
        const char r2[8] = {wag ? '~' : '/', ' ', '`', '-', '-', '\'', ' ', ' '};
        const uint8_t p2[8] = {5u, 0u, 5u, 4u, 4u, 5u, 0u, 0u};
        write_row(out, 0u, r0, p0, 8u, flip_x);
        write_row(out, 1u, r1, p1, 8u, flip_x);
        write_row(out, 2u, r2, p2, 8u, flip_x);
      }
      break;
    }

    case SpeciesId::kClownfish: {
      if (vis.stage == LifeStage::kFry) {
        out.rows = 1u; out.cols = 5u;
        const char r0[5] = {wag ? '}' : '>', '(', '|', eye, mouth};
        const uint8_t p0[5] = {4u, 2u, 4u, 7u, 3u};
        write_row(out, 0u, r0, p0, 5u, flip_x);
      } else if (vis.stage == LifeStage::kElder) {
        out.rows = 3u; out.cols = 10u;
        const char r0[10] = {' ', ' ', '_', '_', '^', '_', '_', '_', ' ', ' '};
        const uint8_t p0[10] = {0u, 0u, 3u, 3u, 4u, 3u, 3u, 4u, 0u, 0u};
        const char r1[10] = {wag ? '}' : ')', '|', '(', '(', '|', '(', '(', '|', eye, mouth};
        const uint8_t p1[10] = {4u, 4u, 2u, 2u, 4u, 2u, 2u, 4u, 7u, 3u};
        const char r2[10] = {' ', ' ', '`', '-', 'v', '-', '-', '\'', ' ', ' '};
        const uint8_t p2[10] = {0u, 0u, 5u, 2u, 4u, 5u, 2u, 4u, 0u, 0u};
        write_row(out, 0u, r0, p0, 10u, flip_x);
        write_row(out, 1u, r1, p1, 10u, flip_x);
        write_row(out, 2u, r2, p2, 10u, flip_x);
      } else {
        out.rows = 3u; out.cols = 8u;
        const char r0[8] = {' ', ' ', '_', '_', '^', '_', ' ', ' '};
        const uint8_t p0[8] = {0u, 0u, 3u, 4u, 3u, 4u, 0u, 0u};
        const char r1[8] = {wag ? '}' : ')', '-', '(', '|', '(', '|', eye, mouth};
        const uint8_t p1[8] = {4u, 2u, 2u, 4u, 2u, 4u, 7u, 3u};
        const char r2[8] = {' ', ' ', '`', 'v', '-', '\'', ' ', ' '};
        const uint8_t p2[8] = {0u, 0u, 5u, 4u, 2u, 4u, 0u, 0u};
        write_row(out, 0u, r0, p0, 8u, flip_x);
        write_row(out, 1u, r1, p1, 8u, flip_x);
        write_row(out, 2u, r2, p2, 8u, flip_x);
      }
      break;
    }

    case SpeciesId::kBass: {
      if (vis.stage == LifeStage::kFry) {
        out.rows = 1u; out.cols = 5u;
        const char r0[5] = {wag ? '}' : '>', '=', '(', eye, mouth};
        const uint8_t p0[5] = {5u, 2u, 3u, 7u, 3u};
        write_row(out, 0u, r0, p0, 5u, flip_x);
      } else if (vis.stage == LifeStage::kElder) {
        out.rows = 3u; out.cols = 11u;
        const char r0[11] = {' ', ' ', ' ', '_', '^', '^', '^', '_', '_', ' ', ' '};
        const uint8_t p0[11] = {0u, 0u, 0u, 3u, 5u, 11u, 5u, 3u, 3u, 0u, 0u};
        const char r1[11] = {wag ? '}' : '>', '=', '=', '(', '=', '=', '=', '=', '(', eye, mouth};
        const uint8_t p1[11] = {5u, 2u, 2u, 2u, 11u, 11u, 11u, 11u, 3u, 7u, 3u};
        const char r2[11] = {' ', ' ', ' ', '`', '-', '-', 'v', '-', '\'', ' ', ' '};
        const uint8_t p2[11] = {0u, 0u, 0u, 4u, 4u, 4u, 5u, 4u, 4u, 0u, 0u};
        write_row(out, 0u, r0, p0, 11u, flip_x);
        write_row(out, 1u, r1, p1, 11u, flip_x);
        write_row(out, 2u, r2, p2, 11u, flip_x);
      } else {
        out.rows = 2u; out.cols = 9u;
        const char r0[9] = {' ', ' ', ' ', '_', '^', '^', '_', ' ', ' '};
        const uint8_t p0[9] = {0u, 0u, 0u, 3u, 5u, 5u, 3u, 0u, 0u};
        const char r1[9] = {wag ? '}' : '>', '=', '(', '-', '=', '=', '(', eye, mouth};
        const uint8_t p1[9] = {5u, 2u, 2u, 11u, 11u, 11u, 3u, 7u, 3u};
        write_row(out, 0u, r0, p0, 9u, flip_x);
        write_row(out, 1u, r1, p1, 9u, flip_x);
      }
      break;
    }

    case SpeciesId::kFlyingFish: {
      const bool spread = vis.wings_spread;
      if (vis.stage == LifeStage::kFry) {
        if (!spread) {
          out.rows = 1u; out.cols = 6u;
          const char r0[6] = {wag ? '}' : '>', '~', '=', '(', eye, mouth};
          const uint8_t p0[6] = {10u, 5u, 2u, 4u, 7u, 3u};
          write_row(out, 0u, r0, p0, 6u, flip_x);
        } else {
          out.rows = 2u; out.cols = 6u;
          const char r0[6] = {' ', ' ', '\\', '=', '\\', ' '};
          const uint8_t p0[6] = {0u, 0u, 5u, 11u, 10u, 0u};
          const char r1[6] = {wag ? '}' : '>', '=', '=', '(', eye, mouth};
          const uint8_t p1[6] = {10u, 2u, 3u, 4u, 7u, 3u};
          write_row(out, 0u, r0, p0, 6u, flip_x);
          write_row(out, 1u, r1, p1, 6u, flip_x);
        }
      } else if (vis.stage == LifeStage::kElder) {
        if (!spread) {
          out.rows = 2u; out.cols = 10u;
          const char r0[10] = {' ', ' ', '~', '~', '~', '~', '_', '_', ' ', ' '};
          const uint8_t p0[10] = {0u, 0u, 10u, 11u, 5u, 10u, 3u, 3u, 0u, 0u};
          const char r1[10] = {wag ? '}' : '>', '=', '=', '=', '(', '=', '=', '(', eye, mouth};
          const uint8_t p1[10] = {10u, 12u, 2u, 3u, 4u, 11u, 3u, 4u, 7u, 4u};
          write_row(out, 0u, r0, p0, 10u, flip_x);
          write_row(out, 1u, r1, p1, 10u, flip_x);
        } else {
          out.rows = 3u; out.cols = 10u;
          const char r0[10] = {' ', ' ', '\\', '=', wag ? '~' : '=', '=', '\\', ' ', ' ', ' '};
          const uint8_t p0[10] = {0u, 0u, 11u, 10u, 11u, 5u, 10u, 0u, 0u, 0u};
          const char r1[10] = {wag ? '}' : '>', '=', '=', '=', '(', '=', '=', '(', eye, mouth};
          const uint8_t p1[10] = {10u, 12u, 2u, 3u, 4u, 11u, 3u, 4u, 7u, 4u};
          const char r2[10] = {' ', ' ', ' ', ' ', '/', '=', '/', ' ', ' ', ' '};
          const uint8_t p2[10] = {0u, 0u, 0u, 0u, 10u, 5u, 10u, 0u, 0u, 0u};
          write_row(out, 0u, r0, p0, 10u, flip_x);
          write_row(out, 1u, r1, p1, 10u, flip_x);
          write_row(out, 2u, r2, p2, 10u, flip_x);
        }
      } else if (spread) {
        out.rows = 3u; out.cols = 8u;
        const char r0[8] = {' ', ' ', '\\', wag ? '~' : '=', '=', '\\', ' ', ' '};
        const uint8_t p0[8] = {0u, 0u, 10u, 11u, 5u, 10u, 0u, 0u};
        const char r1[8] = {wag ? '}' : '>', '=', '=', '(', '=', '(', eye, mouth};
        const uint8_t p1[8] = {10u, 2u, 2u, 4u, 3u, 4u, 7u, 3u};
        const char r2[8] = {' ', ' ', ' ', '/', '/', ' ', ' ', ' '};
        const uint8_t p2[8] = {0u, 0u, 0u, 10u, 5u, 0u, 0u, 0u};
        write_row(out, 0u, r0, p0, 8u, flip_x);
        write_row(out, 1u, r1, p1, 8u, flip_x);
        write_row(out, 2u, r2, p2, 8u, flip_x);
      } else {
        out.rows = 2u; out.cols = 8u;
        const char r0[8] = {' ', ' ', '~', '~', '~', '_', ' ', ' '};
        const uint8_t p0[8] = {0u, 0u, 5u, 10u, 5u, 3u, 0u, 0u};
        const char r1[8] = {wag ? '}' : '>', '=', '=', '(', '=', '(', eye, mouth};
        const uint8_t p1[8] = {10u, 2u, 2u, 4u, 3u, 4u, 7u, 3u};
        write_row(out, 0u, r0, p0, 8u, flip_x);
        write_row(out, 1u, r1, p1, 8u, flip_x);
      }
      break;
    }

    default:
      break;
  }
}

void draw_glow_fish_strip(const StripRect& sr, int32_t anchor_x_px, int32_t anchor_y_px,
                          const FishVisual& vis, uint32_t tick, bool be, uint16_t* dst) {
  constexpr int32_t kScale  = 2;
  constexpr int32_t kCols   = 7;
  constexpr int32_t kRows   = 9;
  constexpr int32_t kCharW  = kCols * kScale; // 14 px
  constexpr int32_t kCharH  = kRows * kScale; // 18 px
  constexpr int32_t kPitch  = 13;             // 92 x 18 px total
  constexpr int32_t kTotalW = 6 * kPitch + kCharW;

  const int32_t x0 = anchor_x_px - (kTotalW / 2);
  const int32_t y0 = anchor_y_px - (kCharH / 2);
  const int32_t wave_pad = (vis.wave_amp > 0u) ? (static_cast<int32_t>(vis.wave_amp) + 5) : 3;

  if (y0 + kCharH + wave_pad < sr.y0_px || y0 - wave_pad >= sr.y0_px + sr.strip_h_px) {
    return;
  }

  const bool facing_right = (vis.facing_x >= 0);
  const char eye = vis.blinking ? '-' : 'o';
  const char glyphs[7] = {
      facing_right ? '>' : '<',
      facing_right ? '<' : eye,
      facing_right ? '(' : ')',
      facing_right ? '(' : ')',
      facing_right ? '(' : ')',
      facing_right ? eye : '>',
      facing_right ? '>' : '<',
  };

  int32_t seg_dy[7]{};
  if (vis.wave_amp > 0u) {
    static constexpr int32_t kEnvQ4[7] = {5, 9, 14, 18, 20, 18, 16};
    const int32_t amp = static_cast<int32_t>(vis.wave_amp);
    const int32_t base_ph = static_cast<int32_t>(vis.wave_phase);
    for (int32_t gi = 0; gi < 7; ++gi) {
      const int32_t dist = facing_right ? (6 - gi) : gi;
      const int32_t ph = (base_ph - dist * 9) & 63;
      const int32_t raw = amp * kEnvQ4[dist] * static_cast<int32_t>(sin64_q8(ph));
      seg_dy[gi] = (raw >= 0) ? ((raw + 2048) >> 12) : -(((-raw) + 2048) >> 12);
    }
  }

  const size_t breath_idx = static_cast<size_t>((tick / 10u) % 12u);
  const Rgb8 orth = kOrthHalo[breath_idx];
  const Rgb8 diag = kDiagHalo[breath_idx];

  const uint16_t col_core = pack_rgb565(72, 248, 255, be);
  const uint16_t col_hi   = pack_rgb565(184, 255, 255, be);
  const uint16_t col_eye  = pack_rgb565(120, 248, 255, be);

  // Pass 1: Soft 1px Gamma-2.2 bloom halo
  for (int32_t gi = 0; gi < 7; ++gi) {
    const Glyph7x9 g = glow_glyph_7x9(glyphs[gi]);
    const int32_t gx0 = x0 + gi * kPitch;
    const int32_t gy0 = y0 + seg_dy[gi];
    for (int32_t r = 0; r < kRows; ++r) {
      const uint8_t row_bits = g.rows[r];
      if (row_bits == 0u) continue;
      for (int32_t c = 0; c < kCols; ++c) {
        if ((row_bits & (0x40u >> c)) == 0u) continue;
        const int32_t bx = gx0 + c * kScale;
        const int32_t by = gy0 + r * kScale;
        plot_additive_clip(sr, dst, bx - 1, by - 1, diag.r, diag.g, diag.b, be);
        plot_additive_clip(sr, dst, bx + 2, by - 1, diag.r, diag.g, diag.b, be);
        plot_additive_clip(sr, dst, bx - 1, by + 2, diag.r, diag.g, diag.b, be);
        plot_additive_clip(sr, dst, bx + 2, by + 2, diag.r, diag.g, diag.b, be);
        plot_additive_clip(sr, dst, bx,     by - 1, orth.r, orth.g, orth.b, be);
        plot_additive_clip(sr, dst, bx + 1, by - 1, orth.r, orth.g, orth.b, be);
        plot_additive_clip(sr, dst, bx,     by + 2, orth.r, orth.g, orth.b, be);
        plot_additive_clip(sr, dst, bx + 1, by + 2, orth.r, orth.g, orth.b, be);
        plot_additive_clip(sr, dst, bx - 1, by,     orth.r, orth.g, orth.b, be);
        plot_additive_clip(sr, dst, bx - 1, by + 1, orth.r, orth.g, orth.b, be);
        plot_additive_clip(sr, dst, bx + 2, by,     orth.r, orth.g, orth.b, be);
        plot_additive_clip(sr, dst, bx + 2, by + 1, orth.r, orth.g, orth.b, be);
      }
    }
  }

  // Pass 2: Crisp luminous ice-cyan core
  for (int32_t gi = 0; gi < 7; ++gi) {
    const bool is_eye = (facing_right && gi == 5) || (!facing_right && gi == 1);
    const Glyph7x9 g = glow_glyph_7x9(glyphs[gi]);
    const int32_t gx0 = x0 + gi * kPitch;
    const int32_t gy0 = y0 + seg_dy[gi];
    const uint16_t main_c = is_eye ? col_eye : col_core;
    for (int32_t r = 0; r < kRows; ++r) {
      const uint8_t row_bits = g.rows[r];
      if (row_bits == 0u) continue;
      for (int32_t c = 0; c < kCols; ++c) {
        if ((row_bits & (0x40u >> c)) == 0u) continue;
        const int32_t bx = gx0 + c * kScale;
        const int32_t by = gy0 + r * kScale;
        plot_clip(sr, dst, bx,     by,     ((r == 3 || r == 4) && !is_eye) ? col_hi : main_c);
        plot_clip(sr, dst, bx + 1, by,     main_c);
        plot_clip(sr, dst, bx,     by + 1, main_c);
        plot_clip(sr, dst, bx + 1, by + 1, ((r == 4 || r == 5) && !is_eye) ? col_hi : main_c);
      }
    }
  }
}

} // namespace

void bake_all_species_palettes(bool big_endian,
                               uint16_t out[static_cast<size_t>(SpeciesId::kCount)][16]) {
  const uint8_t (*const kSrc[static_cast<size_t>(SpeciesId::kCount)])[3] = {
      kPalGlow, kPalGoldfish, kPalClownfish, kPalBass, kPalFlyingFish,
  };
  for (size_t s = 0u; s < static_cast<size_t>(SpeciesId::kCount); ++s) {
    out[s][0] = 0u;
    for (size_t i = 1u; i < 16u; ++i) {
      uint8_t r = kSrc[s][i][0];
      uint8_t g = kSrc[s][i][1];
      uint8_t b = kSrc[s][i][2];
      if (r < 24u && g < 24u && b < 24u) {
        r = 36u; g = 42u; b = 56u;
      }
      out[s][i] = pack_rgb565(r, g, b, big_endian);
    }
  }
}

DirtyHalfExtents fish_dirty_extents(const FishVisual& vis) {
  if (vis.species == SpeciesId::kGlowFish) {
    return DirtyHalfExtents{52, 22, 22};
  }
  FishVisual probe = vis;
  if (vis.species == SpeciesId::kFlyingFish) probe.wings_spread = true;
  AsciiCanvas cv{};
  build_ascii_species(probe, cv);
  const int32_t total_w = static_cast<int32_t>(cv.cols) * kAsciiPitchX;
  const int32_t total_h = static_cast<int32_t>(cv.rows) * kAsciiPitchY;
  constexpr int32_t kWavePad = 6;
  return DirtyHalfExtents{
      (total_w >> 1) + 4,
      (total_h >> 1) + kWavePad + 2,
      (total_h >> 1) + kWavePad + 2,
  };
}

void draw_fish_strip(const StripRect& sr, int32_t anchor_x_px, int32_t anchor_y_px,
                     const FishVisual& vis, const uint16_t species_pal[16],
                     uint32_t tick, bool big_endian, uint16_t* dst) {
  if (vis.species == SpeciesId::kGlowFish) {
    draw_glow_fish_strip(sr, anchor_x_px, anchor_y_px, vis, tick, big_endian, dst);
    return;
  }

  AsciiCanvas cv{};
  build_ascii_species(vis, cv);
  if (cv.rows == 0u || cv.cols == 0u) return;

  const int32_t total_w = static_cast<int32_t>(cv.cols) * kAsciiPitchX;
  const int32_t total_h = static_cast<int32_t>(cv.rows) * kAsciiPitchY;
  const int32_t x0 = anchor_x_px - (total_w / 2);
  const int32_t y0 = anchor_y_px - (total_h / 2);
  const int32_t wave_pad = (vis.wave_amp > 0u) ? (static_cast<int32_t>(vis.wave_amp) + 2) : 0;

  if (y0 + total_h + wave_pad <= sr.y0_px || y0 - wave_pad >= sr.y0_px + sr.strip_h_px) {
    return;
  }

  int8_t col_dy[12]{};
  if (vis.wave_amp > 0u && cv.cols > 1u) {
    const bool flip_x = (vis.facing_x < 0);
    const int32_t amp = min_i32(static_cast<int32_t>(vis.wave_amp), 3);
    const int32_t base_ph = static_cast<int32_t>(vis.wave_phase);
    const int32_t max_d = static_cast<int32_t>(cv.cols - 1u);
    for (uint8_t c = 0u; c < cv.cols; ++c) {
      const int32_t dist = flip_x ? static_cast<int32_t>(c) : (max_d - static_cast<int32_t>(c));
      const int32_t env_q4 = 4 + (dist * 14) / max_d;
      const int32_t ph = (base_ph - dist * 8) & 63;
      const int32_t raw = amp * env_q4 * static_cast<int32_t>(sin64_q8(ph));
      const int32_t dy = (raw >= 0) ? ((raw + 2048) >> 12) : -(((-raw) + 2048) >> 12);
      col_dy[c] = clamp_i8(dy, -3, 3);
    }
  }

  const uint16_t fallback_c = pack_rgb565(220, 240, 255, big_endian);
  for (uint8_t r = 0u; r < cv.rows; ++r) {
    const int32_t gy = y0 + static_cast<int32_t>(r) * kAsciiPitchY;
    if (gy + kAsciiPitchY + wave_pad <= sr.y0_px ||
        gy - wave_pad >= sr.y0_px + sr.strip_h_px) {
      continue;
    }
    for (uint8_t c = 0u; c < cv.cols; ++c) {
      const char ch = cv.ch[r][c];
      if (ch == ' ' || ch == '\0') continue;
      const uint8_t pi = cv.pal[r][c] & 0x0Fu;
      const uint16_t col = (pi != 0u) ? species_pal[pi] : fallback_c;
      draw_glyph_5x7(sr, dst, x0 + static_cast<int32_t>(c) * kAsciiPitchX,
                     gy + static_cast<int32_t>(col_dy[c]), ch, kAsciiScale, col);
    }
  }
}

void draw_glow_bubble(const StripRect& sr, int32_t cx_px, int32_t cy_px,
                      uint8_t size_tier, bool big_endian, uint16_t* dst) {
  static constexpr uint8_t kBubS[5][5] = {
      {0, 1, 1, 1, 0},
      {1, 2, 0, 0, 1},
      {1, 0, 0, 0, 1},
      {1, 0, 0, 0, 1},
      {0, 1, 1, 1, 0},
  };
  static constexpr uint8_t kBubM[7][7] = {
      {0, 0, 1, 1, 1, 0, 0},
      {0, 1, 2, 0, 0, 1, 0},
      {1, 2, 0, 0, 0, 0, 1},
      {1, 0, 0, 0, 0, 0, 1},
      {1, 0, 0, 0, 0, 0, 1},
      {0, 1, 0, 0, 0, 1, 0},
      {0, 0, 1, 1, 1, 0, 0},
  };
  static constexpr uint8_t kBubL[9][9] = {
      {0, 0, 1, 1, 1, 1, 1, 0, 0},
      {0, 1, 2, 1, 0, 0, 1, 1, 0},
      {1, 2, 0, 0, 0, 0, 0, 0, 1},
      {1, 1, 0, 0, 0, 0, 0, 0, 1},
      {1, 0, 0, 0, 0, 0, 0, 0, 1},
      {1, 0, 0, 0, 0, 0, 0, 1, 1},
      {1, 0, 0, 0, 0, 0, 0, 0, 1},
      {0, 1, 1, 0, 0, 0, 1, 1, 0},
      {0, 0, 1, 1, 1, 1, 1, 0, 0},
  };

  const int32_t dim = (size_tier == 0u) ? 5 : ((size_tier >= 2u) ? 9 : 7);
  const int32_t half = dim / 2;
  const int32_t x0 = cx_px - half;
  const int32_t y0 = cy_px - half;
  if (y0 + dim + 1 < sr.y0_px || y0 - 1 >= sr.y0_px + sr.strip_h_px) return;

  auto sample = [&](int32_t r, int32_t c) -> uint8_t {
    if (size_tier == 0u) return kBubS[r][c];
    if (size_tier >= 2u) return kBubL[r][c];
    return kBubM[r][c];
  };

  for (int32_t r = 0; r < dim; ++r) {
    for (int32_t c = 0; c < dim; ++c) {
      if (sample(r, c) == 0u) continue;
      const int32_t px = x0 + c;
      const int32_t py = y0 + r;
      plot_additive_clip(sr, dst, px - 1, py,     24, 152, 196, big_endian);
      plot_additive_clip(sr, dst, px + 1, py,     24, 152, 196, big_endian);
      plot_additive_clip(sr, dst, px,     py - 1, 24, 152, 196, big_endian);
      plot_additive_clip(sr, dst, px,     py + 1, 24, 152, 196, big_endian);
    }
  }

  const uint16_t col_ring = pack_rgb565(64, 244, 255, big_endian);
  const uint16_t col_hi   = pack_rgb565(208, 255, 255, big_endian);
  for (int32_t r = 0; r < dim; ++r) {
    const int32_t py = y0 + r;
    if (py < sr.y0_px || py >= sr.y0_px + sr.strip_h_px) continue;
    for (int32_t c = 0; c < dim; ++c) {
      const uint8_t v = sample(r, c);
      if (v == 0u) continue;
      plot_clip(sr, dst, x0 + c, py, (v == 2u) ? col_hi : col_ring);
    }
  }
}

void draw_munch_popup(const StripRect& sr, int32_t cx_px, int32_t cy_px,
                      uint8_t life_rem, bool big_endian, uint16_t* dst) {
  static constexpr const char kText[] = "*munch*";
  constexpr int32_t kLen = 7;
  constexpr int32_t kPitch = 6;
  constexpr int32_t kTotalW = (kLen - 1) * kPitch + 5;
  const int32_t x0 = cx_px - (kTotalW / 2);
  const int32_t y0 = cy_px - 3;

  if (y0 + 8 < sr.y0_px || y0 - 1 >= sr.y0_px + sr.strip_h_px) return;

  const int32_t fade_q8 = (life_rem < 8u) ? (static_cast<int32_t>(life_rem) * 32) : 256;
  const uint8_t hr = static_cast<uint8_t>((28 * fade_q8) >> 8);
  const uint8_t hg = static_cast<uint8_t>((164 * fade_q8) >> 8);
  const uint8_t hb = static_cast<uint8_t>((196 * fade_q8) >> 8);

  const uint8_t cr = static_cast<uint8_t>((236 * fade_q8) >> 8);
  const uint8_t cg = static_cast<uint8_t>((255 * fade_q8) >> 8);
  const uint8_t cb = static_cast<uint8_t>((255 * fade_q8) >> 8);
  const uint16_t col_core = pack_rgb565(cr, cg, cb, big_endian);

  for (int32_t i = 0; i < kLen; ++i) {
    const Glyph5x7 g = get_glyph_5x7(kText[i]);
    const int32_t gx = x0 + i * kPitch;
    for (int32_t r = 0; r < 7; ++r) {
      const uint8_t bits = g.rows[r];
      if (bits == 0u) continue;
      for (int32_t c = 0; c < 5; ++c) {
        if ((bits & (0x10u >> c)) == 0u) continue;
        const int32_t px = gx + c;
        const int32_t py = y0 + r;
        plot_additive_clip(sr, dst, px - 1, py,     hr, hg, hb, big_endian);
        plot_additive_clip(sr, dst, px + 1, py,     hr, hg, hb, big_endian);
        plot_additive_clip(sr, dst, px,     py - 1, hr, hg, hb, big_endian);
        plot_additive_clip(sr, dst, px,     py + 1, hr, hg, hb, big_endian);
      }
    }
  }

  for (int32_t i = 0; i < kLen; ++i) {
    draw_glyph_5x7(sr, dst, x0 + i * kPitch, y0, kText[i], 1, col_core);
  }
}

} // namespace ascii_ocean::detail
