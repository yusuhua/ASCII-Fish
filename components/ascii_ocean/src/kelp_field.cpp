/**
 * @file kelp_field.cpp
 * @brief 10-column dynamic swaying & trimmable ASCII ocean kelp simulation and renderer.
 */

#include "ascii_ocean/ocean_world.hpp"

#include "draw_5x7.hpp"

namespace ascii_ocean {

namespace {

inline constexpr uint16_t kKelpGrowPeriodSec = 45u;

} // namespace

void KelpField::reset(const BoardGeometry& geom, int32_t seabed_gy) {
  static constexpr uint8_t kInitPct[kKelpColumns] = {
      30u, 44u, 24u, 48u, 34u, 40u, 50u, 26u, 42u, 32u};

  const int32_t span_x = geom.grid_w - 16;
  const int32_t base_gy = clamp_i32(seabed_gy - 1, 8, geom.grid_h - 2);
  const uint8_t max_h = static_cast<uint8_t>(clamp_i32(seabed_gy - 8, 8, 200));
  const int32_t depth_ref = base_gy + 1;

  for (size_t i = 0u; i < kKelpColumns; ++i) {
    KelpColumn& col = cols_[i];
    col.gx = static_cast<uint8_t>(
        8 + (span_x * static_cast<int32_t>(i) + span_x / 2) /
                static_cast<int32_t>(kKelpColumns));
    col.base_gy = static_cast<uint8_t>(base_gy);
    col.max_cells = max_h;
    const int32_t init_h = (depth_ref * static_cast<int32_t>(kInitPct[i])) / 100;
    col.height_cells = static_cast<uint8_t>(clamp_i32(init_h, 6, max_h));
    // Stagger growth phase cleanly inside [0 .. kKelpGrowPeriodSec - 1]
    col.grow_sec = static_cast<uint16_t>((i * 7u) % kKelpGrowPeriodSec);
  }
}

void KelpField::tick(const BoardGeometry& geom, uint32_t tick,
                     bool allow_growth, DirtyTracker& dirty) {
  // Mark kelp columns dirty when sway_step (= tick >> 4) actually changes
  if ((tick & 15u) == 0u) {
    for (size_t i = 0u; i < kKelpColumns; ++i) {
      const KelpColumn& col = cols_[i];
      if (col.height_cells == 0u) continue;
      const int32_t cx_px = static_cast<int32_t>(col.gx) * geom.cell_px;
      const int32_t y0 =
          (static_cast<int32_t>(col.base_gy) - static_cast<int32_t>(col.height_cells)) *
          geom.cell_px;
      const int32_t y1 = static_cast<int32_t>(col.base_gy + 1) * geom.cell_px;
      dirty.mark_rect_px(cx_px - 8, y0 - 16, cx_px + 10, y1 + 8);
    }
  }

  // Gentle 1 Hz kelp growth
  if (allow_growth && (tick % 30u) == 0u) {
    for (size_t i = 0u; i < kKelpColumns; ++i) {
      KelpColumn& col = cols_[i];
      if (col.height_cells < col.max_cells) {
        if (++col.grow_sec >= kKelpGrowPeriodSec) {
          col.grow_sec = 0u;
          ++col.height_cells;
          const int32_t cx_px = static_cast<int32_t>(col.gx) * geom.cell_px;
          const int32_t y0 =
              (static_cast<int32_t>(col.base_gy) - static_cast<int32_t>(col.height_cells)) *
              geom.cell_px;
          dirty.mark_rect_px(cx_px - 8, y0 - 14, cx_px + 10,
                             static_cast<int32_t>(col.base_gy + 1) * geom.cell_px + 8);
        }
      }
    }
  }
}

int32_t KelpField::trim(const BoardGeometry& geom, int32_t gx, int32_t gy,
                        int32_t r, DirtyTracker& dirty) {
  r = clamp_i32(r, 1, 16);
  int32_t trimmed = 0;
  for (size_t i = 0u; i < kKelpColumns; ++i) {
    KelpColumn& col = cols_[i];
    if (abs_i32(static_cast<int32_t>(col.gx) - gx) > r) continue;
    const int32_t tip_gy =
        static_cast<int32_t>(col.base_gy) - static_cast<int32_t>(col.height_cells) + 1;
    if (gy >= tip_gy - 4 && gy <= static_cast<int32_t>(col.base_gy)) {
      const int32_t target_h = clamp_i32(static_cast<int32_t>(col.base_gy) - gy, 4,
                                         static_cast<int32_t>(col.max_cells));
      if (target_h < static_cast<int32_t>(col.height_cells)) {
        const int32_t cut = static_cast<int32_t>(col.height_cells) - target_h;
        const int32_t old_top_px = (tip_gy - 1) * geom.cell_px;
        col.height_cells = static_cast<uint8_t>(target_h);
        col.grow_sec = 0u;
        const int32_t cx_px = static_cast<int32_t>(col.gx) * geom.cell_px;
        dirty.mark_rect_px(cx_px - 8, old_top_px - 14, cx_px + 10,
                           static_cast<int32_t>(col.base_gy + 1) * geom.cell_px + 8);
        trimmed += cut;
      }
    }
  }
  return trimmed;
}

bool KelpField::find_nearest_shelter_um(const BoardGeometry& geom,
                                        int32_t x_um, int32_t y_um,
                                        int32_t& out_x_um, int32_t& out_y_um) const {
  int32_t best_dist = 0x7FFFFFFF;
  bool found = false;
  for (size_t i = 0u; i < kKelpColumns; ++i) {
    const KelpColumn& k = cols_[i];
    if (k.height_cells < 6u) continue;
    const int32_t mid_gy =
        static_cast<int32_t>(k.base_gy) - static_cast<int32_t>(k.height_cells / 2u);
    const int32_t kx = geom.cell_center_um(k.gx);
    const int32_t ky = geom.cell_center_um(mid_gy);
    const int32_t d = abs_i32(kx - x_um) + abs_i32(ky - y_um);
    if (d < best_dist) {
      best_dist = d;
      out_x_um = kx;
      out_y_um = ky;
      found = true;
    }
  }
  return found;
}

void KelpField::render_strip(const BoardGeometry& geom, const StripRect& sr,
                             uint32_t tick, const uint16_t ascii_pal[12],
                             uint16_t* dst) const {
  const int32_t x0_px = sr.x0_px;
  const int32_t y0_px = sr.y0_px;
  const int32_t x1_px = x0_px + sr.span_w_px - 1;
  const int32_t y1_px = y0_px + sr.strip_h_px - 1;
  const uint32_t sway_step = tick >> 4;

  for (size_t i = 0u; i < kKelpColumns; ++i) {
    const KelpColumn& k = cols_[i];
    if (k.height_cells == 0u) continue;
    const int32_t base_x = static_cast<int32_t>(k.gx) * geom.cell_px;
    if (base_x + 7 < x0_px || base_x - 3 > x1_px) continue;

    const int32_t base_y_px = static_cast<int32_t>(k.base_gy) * geom.cell_px;
    const int32_t top_y_px =
        (static_cast<int32_t>(k.base_gy) - static_cast<int32_t>(k.height_cells) + 1) *
        geom.cell_px;
    if (top_y_px - 8 > y1_px || base_y_px + 7 < y0_px) continue;

    const uint8_t col_thr = (k.max_cells > 0u)
                                ? static_cast<uint8_t>((static_cast<int32_t>(k.max_cells) * 3) / 4)
                                : 8u;
    const bool stalk_overgrown = (k.height_cells > col_thr);
    const int32_t total_px = base_y_px - top_y_px + 2;
    const int32_t segs = (total_px + 6) / 7;

    for (int32_t s = 0; s < segs; ++s) {
      const int32_t gy_px = base_y_px - 5 - s * 7;
      if (gy_px + 7 < y0_px || gy_px > y1_px) continue;

      const bool is_tip = (s == segs - 1);
      const int32_t cell_h_here = (s * 7) / geom.cell_px + 1;
      const bool seg_over = stalk_overgrown && (cell_h_here > static_cast<int32_t>(col_thr) - 2);
      const uint32_t ph =
          (sway_step + static_cast<uint32_t>(s) + static_cast<uint32_t>(i)) & 3u;
      const int32_t sway_dx = (ph == 1u) ? 1 : ((ph == 3u) ? -1 : 0);

      char ch = '|';
      if (is_tip) {
        ch = seg_over ? '*' : ((ph & 1u) ? '{' : '^');
      } else {
        ch = ((s + static_cast<int32_t>(sway_step & 1u)) & 1) ? '(' : ')';
      }

      uint16_t col = is_tip ? ascii_pal[2] : ascii_pal[3];
      if (seg_over) {
        col = is_tip ? ascii_pal[5] : ascii_pal[4];
      }
      detail::draw_glyph_5x7(sr, dst, base_x + sway_dx, gy_px, ch, 1, col);
    }
  }
}

} // namespace ascii_ocean
