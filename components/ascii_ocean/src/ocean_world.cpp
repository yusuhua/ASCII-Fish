/**
 * @file ocean_world.cpp
 * @brief ASCII Ocean simulation (fish schooling, kelp shelter, foraging, bubbles) & renderer.
 */

#include "ascii_ocean/ocean_world.hpp"

#include <cstring>

#include "draw_5x7.hpp"

namespace ascii_ocean {
namespace {

inline constexpr uint32_t kMunchCooldownTicks = 90u;

void species_hitbox_um(SpeciesId sp, LifeStage st, uint16_t& hw, uint16_t& hh) {
  if (sp == SpeciesId::kGlowFish) {
    hw = 4500u;
    hh = 1000u;
    return;
  }
  if (st == LifeStage::kFry) {
    hw = 2700u;
    hh = 750u;
  } else if (st == LifeStage::kElder) {
    hw = 5200u;
    hh = 1900u;
  } else {
    hw = 4200u;
    hh = 1600u;
  }
}

} // namespace

void AsciiOceanWorld::init(const BoardGeometry& geom, uint32_t rng_seed,
                           bool big_endian_rgb565) {
  geom_ = geom;
  seabed_gy_ = geom_.grid_h - 6;
  big_endian_rgb565_ = big_endian_rgb565;
  rng_.seed(rng_seed);
  dirty_.configure(geom_);
  bake_palettes();
  reset_default();
}

void AsciiOceanWorld::bake_palettes() {
  detail::bake_ascii_ocean_palette(big_endian_rgb565_, ascii_pal_);
  detail::bake_all_species_palettes(big_endian_rgb565_, species_pal_);
}

void AsciiOceanWorld::reset_default() {
  for (size_t i = 0u; i < kMaxFish; ++i) fish_[i] = FishEntity{};
  for (size_t i = 0u; i < kMaxFood; ++i) food_[i] = FoodPellet{};
  for (size_t i = 0u; i < kMaxBubbles; ++i) bubbles_[i] = BubbleObj{};
  for (size_t i = 0u; i < kMaxParticles; ++i) particles_[i] = Particle{};

  tick_ = 0u;
  last_munch_tick_ = 0u;
  particle_cursor_ = 0u;
  paused_ = false;
  kelp_.reset(geom_, seabed_gy_);

  // Seed default open-source ASCII Ocean showcase fish
  (void)spawn_fish(SpeciesId::kGlowFish,   LifeStage::kAdult, geom_.disp_w_px / 2, geom_.disp_h_px / 3);
  (void)spawn_fish(SpeciesId::kGoldfish,   LifeStage::kAdult, geom_.disp_w_px / 3, (geom_.disp_h_px * 55) / 100);
  (void)spawn_fish(SpeciesId::kClownfish,  LifeStage::kAdult, (geom_.disp_w_px * 7) / 10, (geom_.disp_h_px * 65) / 100);
  (void)spawn_fish(SpeciesId::kBass,       LifeStage::kFry,   (geom_.disp_w_px * 2) / 5, (geom_.disp_h_px * 72) / 100);
  (void)spawn_fish(SpeciesId::kFlyingFish, LifeStage::kAdult, (geom_.disp_w_px * 3) / 5, (geom_.disp_h_px * 22) / 100);

  dirty_.mark_all();
}

bool AsciiOceanWorld::spawn_fish(SpeciesId species, LifeStage stage,
                                 int32_t x_px, int32_t y_px) {
  if (static_cast<uint8_t>(species) >= static_cast<uint8_t>(SpeciesId::kCount)) {
    return false;
  }
  size_t slot = kMaxFish;
  for (size_t i = 0u; i < kMaxFish; ++i) {
    if (!fish_[i].active) {
      slot = i;
      break;
    }
  }
  if (slot >= kMaxFish) return false;

  FishEntity& f = fish_[slot];
  f = FishEntity{};
  f.active = true;
  f.species = species;
  f.stage = stage;
  species_hitbox_um(species, stage, f.half_w_um, f.half_h_um);

  const int32_t min_x = static_cast<int32_t>(f.half_w_um) + geom_.cell_um * 3;
  const int32_t max_x = geom_.phys_w_um - min_x;
  const int32_t min_y = static_cast<int32_t>(f.half_h_um) + geom_.cell_um * 6;
  const int32_t max_y = seabed_gy_ * geom_.cell_um - static_cast<int32_t>(f.half_h_um) - geom_.cell_um * 4;

  const int32_t raw_x = (x_px >= 0) ? geom_.px_to_um(x_px) : rng_.next_range(min_x, max_x);
  const int32_t raw_y = (y_px >= 0) ? geom_.px_to_um(y_px) : rng_.next_range(min_y, max_y);
  f.x_um = clamp_i32(raw_x, min_x, max_x);
  f.y_um = clamp_i32(raw_y, min_y, max_y);

  f.facing_x = ((rng_.next() & 1u) == 0u) ? 1 : -1;
  f.heading_ang64 = (f.facing_x >= 0) ? 0u : 32u;
  f.wander_dx = static_cast<int8_t>(f.facing_x * 12);
  f.wander_dy = static_cast<int8_t>(rng_.next_range(-3, 3));
  f.wander_timer = static_cast<uint8_t>(25u + rng_.next_bound(45u));
  f.wave_phase = static_cast<uint8_t>(rng_.next_bound(64u));
  f.wave_amp = (species == SpeciesId::kGlowFish) ? 3u : 2u;
  f.blink_cd = static_cast<uint16_t>(60u + rng_.next_bound(120u));
  f.bubble_idle_cd = static_cast<uint8_t>(45u + rng_.next_bound(90u));
  f.wing_cd = static_cast<uint16_t>(90u + rng_.next_bound(120u));

  mark_fish_dirty(f);
  return true;
}

void AsciiOceanWorld::clear_fish() {
  for (size_t i = 0u; i < kMaxFish; ++i) {
    if (fish_[i].active) {
      mark_fish_dirty(fish_[i]);
      fish_[i].active = false;
    }
  }
}

uint8_t AsciiOceanWorld::drop_food_px(int32_t x_px, int32_t y_px, uint8_t count) {
  uint8_t spawned = 0u;
  const int32_t cx_px = (x_px >= 0) ? x_px : rng_.next_range(28, geom_.disp_w_px - 28);
  const int32_t cy_px = (y_px >= 0) ? y_px : 18;

  for (uint8_t n = 0u; n < count; ++n) {
    size_t slot = kMaxFood;
    uint16_t oldest_life = 0u;
    size_t oldest_idx = 0u;
    for (size_t i = 0u; i < kMaxFood; ++i) {
      if (!food_[i].active) {
        slot = i;
        break;
      }
      if (food_[i].life >= oldest_life) {
        oldest_life = food_[i].life;
        oldest_idx = i;
      }
    }
    if (slot >= kMaxFood) {
      slot = oldest_idx;
      const int32_t ox = geom_.um_to_px(food_[slot].x_um);
      const int32_t oy = geom_.um_to_px(food_[slot].y_um);
      dirty_.mark_rect_px(ox - 6, oy - 6, ox + 6, oy + 6);
    }

    const int32_t jx = rng_.next_range(-12, 12);
    const int32_t jy = rng_.next_range(-4, 6);
    const int32_t px = clamp_i32(cx_px + jx, 10, geom_.disp_w_px - 10);
    const int32_t py = clamp_i32(cy_px + jy, 8, (seabed_gy_ - 2) * geom_.cell_px);

    FoodPellet& p = food_[slot];
    p.active = true;
    p.x_um = geom_.px_to_um(px);
    p.y_um = geom_.px_to_um(py);
    p.vx_q4 = static_cast<int16_t>(rng_.next_range(-6, 6));
    p.vy_q4 = static_cast<int16_t>(rng_.next_range(4, 10));
    p.nutrition = 1u;
    p.life = 0u;
    dirty_.mark_rect_px(px - 6, py - 6, px + 6, py + 6);
    ++spawned;
  }

  emit_particles(ParticleKind::kSplash, cx_px, cy_px, 3u);
  return spawned;
}

void AsciiOceanWorld::poke_water_px(int32_t x_px, int32_t y_px, int32_t radius_px) {
  const int32_t px = (x_px >= 0) ? clamp_i32(x_px, 8, geom_.disp_w_px - 8) : (geom_.disp_w_px / 2);
  const int32_t py = (y_px >= 0) ? clamp_i32(y_px, 8, (seabed_gy_ - 2) * geom_.cell_px)
                                 : (geom_.disp_h_px / 2);
  const int32_t ox_um = geom_.px_to_um(px);
  const int32_t oy_um = geom_.px_to_um(py);
  const int32_t r_um = geom_.px_to_um(max_i32(radius_px, 16));
  const int64_t r2 = static_cast<int64_t>(r_um) * r_um;

  emit_particles(ParticleKind::kSplash, px, py, 5u);
  spawn_bubble(ox_um, oy_um, 1u);
  spawn_bubble(ox_um + 400, oy_um - 200, 0u);

  for (size_t i = 0u; i < kMaxFish; ++i) {
    FishEntity& f = fish_[i];
    if (!f.active) continue;
    const int64_t dx = static_cast<int64_t>(f.x_um) - ox_um;
    const int64_t dy = static_cast<int64_t>(f.y_um) - oy_um;
    if (dx * dx + dy * dy > r2) continue;

    int64_t sx = dx, sy = dy;
    if (sx == 0 && sy == 0) {
      sx = (f.facing_x >= 0) ? -120 : 120;
      sy = -60;
    }
    const int64_t m = (abs_i64(sx) > abs_i64(sy)) ? abs_i64(sx) : abs_i64(sy);
    f.startle_dx = static_cast<int8_t>(clamp_i32(static_cast<int32_t>((sx * 16) / m), -16, 16));
    f.startle_dy = static_cast<int8_t>(clamp_i32(static_cast<int32_t>((sy * 12) / m), -12, 12));
    f.startle_ticks = static_cast<uint8_t>(26u + rng_.next_bound(14u));
    if (f.startle_dx > 2) f.facing_x = 1;
    else if (f.startle_dx < -2) f.facing_x = -1;
    f.heading_ang64 = static_cast<uint8_t>(atan2_64(f.startle_dy, f.startle_dx));
    f.bubble_burst_rem = 3u;
    f.bubble_burst_cd = 0u;
  }
}

int32_t AsciiOceanWorld::trim_kelp_px(int32_t x_px, int32_t y_px, int32_t radius_cells) {
  const int32_t px = (x_px >= 0) ? clamp_i32(x_px, 0, geom_.disp_w_px - 1) : (geom_.disp_w_px / 2);
  const int32_t py = (y_px >= 0) ? clamp_i32(y_px, 0, geom_.disp_h_px - 1)
                                 : ((geom_.disp_h_px * 65) / 100);
  const int32_t gx = px / geom_.cell_px;
  const int32_t gy = py / geom_.cell_px;
  const int32_t cut = kelp_.trim(geom_, gx, gy, radius_cells, dirty_);
  if (cut > 0) {
    emit_particles(ParticleKind::kLeaf, px, py, static_cast<uint8_t>(min_i32(cut, 6)));
  }
  return cut;
}

void AsciiOceanWorld::spawn_bubble(int32_t x_um, int32_t y_um, uint8_t tier) {
  size_t slot = kMaxBubbles;
  uint16_t oldest = 0u;
  size_t oldest_idx = 0u;
  for (size_t i = 0u; i < kMaxBubbles; ++i) {
    if (!bubbles_[i].active) {
      slot = i;
      break;
    }
    if (bubbles_[i].life >= oldest) {
      oldest = bubbles_[i].life;
      oldest_idx = i;
    }
  }
  if (slot >= kMaxBubbles) {
    slot = oldest_idx;
    const int32_t ox = geom_.um_to_px(bubbles_[slot].x_um);
    const int32_t oy = geom_.um_to_px(bubbles_[slot].y_um);
    dirty_.mark_rect_px(ox - 7, oy - 7, ox + 7, oy + 7);
  }
  BubbleObj& b = bubbles_[slot];
  b.active = true;
  b.x_um = clamp_i32(x_um, geom_.cell_um * 3, geom_.phys_w_um - geom_.cell_um * 3);
  b.y_um = clamp_i32(y_um, geom_.cell_um * 3, (seabed_gy_ - 1) * geom_.cell_um);
  b.vy_q4 = static_cast<int16_t>(-10 - static_cast<int32_t>(tier) * 2);
  b.tier = tier;
  b.life = 0u;
  const int32_t px = geom_.um_to_px(b.x_um);
  const int32_t py = geom_.um_to_px(b.y_um);
  dirty_.mark_rect_px(px - 7, py - 7, px + 7, py + 7);
}

void AsciiOceanWorld::emit_particles(ParticleKind kind, int32_t x_px, int32_t y_px, uint8_t count) {
  for (uint8_t n = 0u; n < count; ++n) {
    Particle& p = particles_[particle_cursor_];
    particle_cursor_ = static_cast<uint8_t>((particle_cursor_ + 1u) % kMaxParticles);
    if (p.life > 0u) mark_particle_dirty(p);

    p.kind = kind;
    p.x_px_q4 = static_cast<int16_t>(clamp_i32(x_px, 2, geom_.disp_w_px - 3) << 4);
    p.y_px_q4 = static_cast<int16_t>(clamp_i32(y_px, 2, geom_.disp_h_px - 3) << 4);
    if (kind == ParticleKind::kMunchText) {
      p.life = 30u;
      p.vx_px_q4 = 0;
      p.vy_px_q4 = -5;
    } else if (kind == ParticleKind::kLeaf) {
      p.life = static_cast<uint8_t>(22u + rng_.next_bound(14u));
      p.vx_px_q4 = static_cast<int8_t>(rng_.next_range(-10, 10));
      p.vy_px_q4 = static_cast<int8_t>(rng_.next_range(-12, -2));
    } else {
      p.life = static_cast<uint8_t>(12u + rng_.next_bound(8u));
      p.vx_px_q4 = static_cast<int8_t>(rng_.next_range(-14, 14));
      p.vy_px_q4 = static_cast<int8_t>(rng_.next_range(-16, -4));
    }
    mark_particle_dirty(p);
  }
}

void AsciiOceanWorld::try_emit_occasional_munch(int32_t x_px, int32_t y_px) {
  if (tick_ > last_munch_tick_ && (tick_ - last_munch_tick_) < kMunchCooldownTicks) {
    return;
  }
  if (rng_.next_bound(4u) != 0u) return; // Sporadic ~25% chance
  for (size_t i = 0u; i < kMaxParticles; ++i) {
    if (particles_[i].life > 0u && particles_[i].kind == ParticleKind::kMunchText) {
      return;
    }
  }
  last_munch_tick_ = tick_;
  emit_particles(ParticleKind::kMunchText,
                 clamp_i32(x_px, 24, geom_.disp_w_px - 24),
                 clamp_i32(y_px, 12, geom_.disp_h_px - 12), 1u);
}

void AsciiOceanWorld::get_mouth_um(const FishEntity& f, int32_t& mx, int32_t& my) const {
  mx = f.x_um + static_cast<int32_t>(f.facing_x) * static_cast<int32_t>(f.half_w_um);
  my = f.y_um;
}

FishVisual AsciiOceanWorld::make_visual(const FishEntity& f) const {
  FishVisual v{};
  v.species = f.species;
  v.stage = f.stage;
  v.facing_x = f.facing_x;
  v.anim_frame = f.anim_frame;
  v.wave_phase = f.wave_phase;
  v.wave_amp = (f.wing_ticks > 0u) ? 0u : f.wave_amp;
  v.blinking = (f.blink_ticks > 0u);
  v.biting = (f.bite_ticks > 0u);
  v.wings_spread = (f.wing_ticks > 0u);
  return v;
}

void AsciiOceanWorld::mark_fish_dirty(const FishEntity& f) {
  const FishVisual v = make_visual(f);
  const DirtyHalfExtents ext = detail::fish_dirty_extents(v);
  const int32_t px = geom_.um_to_px(f.x_um);
  const int32_t py = geom_.um_to_px(f.y_um);
  dirty_.mark_rect_px(px - ext.half_w, py - ext.half_top,
                      px + ext.half_w, py + ext.half_bot);
}

void AsciiOceanWorld::mark_particle_dirty(const Particle& p) {
  const int32_t px = static_cast<int32_t>(p.x_px_q4) >> 4;
  const int32_t py = static_cast<int32_t>(p.y_px_q4) >> 4;
  if (p.kind == ParticleKind::kMunchText) {
    dirty_.mark_rect_px(px - 24, py - 6, px + 24, py + 8);
  } else {
    dirty_.mark_rect_px(px - 4, py - 4, px + 4, py + 4);
  }
}

void AsciiOceanWorld::step_frame() {
  if (paused_) return;
  ++tick_;

  kelp_.tick(geom_, tick_, kelp_growth_enabled_, dirty_);
  step_food();
  for (size_t i = 0u; i < kMaxFish; ++i) {
    if (fish_[i].active) step_fish(i);
  }
  step_bubbles();
  step_particles();
}

void AsciiOceanWorld::step_food() {
  const int32_t floor_um = (seabed_gy_ - 1) * geom_.cell_um;
  for (size_t i = 0u; i < kMaxFood; ++i) {
    FoodPellet& p = food_[i];
    if (!p.active) continue;
    ++p.life;
    const int32_t old_x = geom_.um_to_px(p.x_um);
    const int32_t old_y = geom_.um_to_px(p.y_um);

    if (p.nutrition == 0u || p.life >= 1800u) {
      dirty_.mark_rect_px(old_x - 6, old_y - 6, old_x + 6, old_y + 6);
      p.active = false;
      continue;
    }

    // Gentle drift & sink in water
    if (p.y_um < floor_um) {
      const int32_t sway = sin64_q8(static_cast<int32_t>(tick_ + i * 11u)) >> 6;
      p.vx_q4 = clamp_i16((static_cast<int32_t>(p.vx_q4) * 7) / 8 + sway, -12, 12);
      p.vy_q4 = clamp_i16(static_cast<int32_t>(p.vy_q4) + 1, -8, 9);
      p.x_um = clamp_i32(p.x_um + static_cast<int32_t>(p.vx_q4) * 8,
                         geom_.cell_um * 3, geom_.phys_w_um - geom_.cell_um * 3);
      p.y_um = min_i32(floor_um, p.y_um + static_cast<int32_t>(p.vy_q4) * 8);
    } else {
      p.vx_q4 = 0;
      p.vy_q4 = 0;
    }

    const int32_t nx = geom_.um_to_px(p.x_um);
    const int32_t ny = geom_.um_to_px(p.y_um);
    if (nx != old_x || ny != old_y || ((tick_ & 15u) == 0u)) {
      dirty_.mark_rect_px(old_x - 6, old_y - 6, old_x + 6, old_y + 6);
      dirty_.mark_rect_px(nx - 6, ny - 6, nx + 6, ny + 6);
    }
  }
}

void AsciiOceanWorld::step_bubbles() {
  const int32_t top_um = geom_.cell_um * 3;
  for (size_t i = 0u; i < kMaxBubbles; ++i) {
    BubbleObj& b = bubbles_[i];
    if (!b.active) continue;
    ++b.life;
    const int32_t old_x = geom_.um_to_px(b.x_um);
    const int32_t old_y = geom_.um_to_px(b.y_um);

    const int32_t wobble = sin64_q8(static_cast<int32_t>(b.life * 3u + i * 13u)) >> 5;
    b.x_um = clamp_i32(b.x_um + wobble * 6, geom_.cell_um * 3, geom_.phys_w_um - geom_.cell_um * 3);
    b.y_um += static_cast<int32_t>(b.vy_q4) * 14;

    if (b.y_um <= top_um || b.life >= 240u) {
      dirty_.mark_rect_px(old_x - 7, old_y - 7, old_x + 7, old_y + 7);
      b.active = false;
      continue;
    }

    const int32_t nx = geom_.um_to_px(b.x_um);
    const int32_t ny = geom_.um_to_px(b.y_um);
    dirty_.mark_rect_px(old_x - 7, old_y - 7, old_x + 7, old_y + 7);
    dirty_.mark_rect_px(nx - 7, ny - 7, nx + 7, ny + 7);
  }
}

void AsciiOceanWorld::step_particles() {
  for (size_t i = 0u; i < kMaxParticles; ++i) {
    Particle& p = particles_[i];
    if (p.life == 0u) continue;
    mark_particle_dirty(p);
    --p.life;
    if (p.life == 0u) continue;

    p.x_px_q4 = static_cast<int16_t>(p.x_px_q4 + p.vx_px_q4);
    p.y_px_q4 = static_cast<int16_t>(p.y_px_q4 + p.vy_px_q4);
    if (p.kind != ParticleKind::kMunchText && p.vy_px_q4 < 24) {
      p.vy_px_q4 = static_cast<int8_t>(p.vy_px_q4 + 1);
    }
    mark_particle_dirty(p);
  }
}

void AsciiOceanWorld::step_fish(size_t idx) {
  FishEntity& f = fish_[idx];
  mark_fish_dirty(f);

  // 1) Blink, bite, wing-spread & wave phase timers
  if (f.bite_ticks > 0u) --f.bite_ticks;
  if (f.blink_ticks > 0u) {
    --f.blink_ticks;
  } else if (f.blink_cd > 0u) {
    --f.blink_cd;
  } else {
    f.blink_ticks = 4u;
    f.blink_cd = static_cast<uint16_t>(90u + rng_.next_bound(150u));
  }

  if (f.species == SpeciesId::kFlyingFish) {
    if (f.wing_ticks > 0u) {
      --f.wing_ticks;
    } else if (f.wing_cd > 0u) {
      --f.wing_cd;
    } else {
      f.wing_ticks = 32u;
      f.wing_cd = static_cast<uint16_t>(140u + rng_.next_bound(140u));
    }
  }

  const int32_t spd_mag = abs_i32(f.vx_q4) + abs_i32(f.vy_q4);
  const uint8_t wave_step = (f.startle_ticks > 0u) ? 4u : ((spd_mag > 10) ? 2u : 1u);
  f.wave_phase = static_cast<uint8_t>((f.wave_phase + wave_step) & 63u);

  const uint8_t anim_period = (f.startle_ticks > 0u) ? 3u : 7u;
  if (++f.anim_accum >= anim_period) {
    f.anim_accum = 0u;
    f.anim_frame = static_cast<uint8_t>((f.anim_frame + 1u) & 3u);
  }

  // 2) Continuous bubble bursts from fish mouth
  int32_t mx = 0, my = 0;
  get_mouth_um(f, mx, my);
  if (f.bubble_burst_rem > 0u) {
    if (f.bubble_burst_cd > 0u) {
      --f.bubble_burst_cd;
    } else {
      static constexpr uint8_t kTierLut[8] = {0u, 1u, 2u, 1u, 0u, 2u, 1u, 1u};
      const uint32_t r = rng_.next();
      const uint8_t tier = kTierLut[r & 7u];
      const int32_t jx = static_cast<int32_t>((r >> 3) % 721u) - 360;
      const int32_t jy = -160 - static_cast<int32_t>((r >> 12) % 220u);
      spawn_bubble(mx + jx, my + jy, tier);
      --f.bubble_burst_rem;
      f.bubble_burst_cd = static_cast<uint8_t>(3u + rng_.next_bound(4u));
    }
  } else {
    if (f.bubble_idle_cd > 0u) {
      --f.bubble_idle_cd;
    } else {
      f.bubble_idle_cd = static_cast<uint8_t>(95u + rng_.next_bound(120u));
      f.bubble_burst_rem = static_cast<uint8_t>(2u + rng_.next_bound(3u));
      f.bubble_burst_cd = 0u;
    }
  }

  // 3) Steering decision: Startle > Forage Food > Cruise + Schooling + Species personality
  int32_t steer_x = 0;
  int32_t steer_y = 0;
  int32_t target_speed = 7;

  if (f.startle_ticks > 0u) {
    --f.startle_ticks;
    steer_x = f.startle_dx;
    steer_y = f.startle_dy;
    target_speed = clamp_i32(11 + (static_cast<int32_t>(f.startle_ticks) >> 2), 11, 18);
  } else {
    // Search nearest food pellet
    const int32_t sense_r = (f.species == SpeciesId::kBass) ? (56 * geom_.cell_um)
                                                            : (44 * geom_.cell_um);
    int32_t best_d = sense_r;
    size_t food_idx = kMaxFood;
    for (size_t fi = 0u; fi < kMaxFood; ++fi) {
      if (!food_[fi].active || food_[fi].nutrition == 0u) continue;
      const int32_t d = abs_i32(food_[fi].x_um - mx) + abs_i32(food_[fi].y_um - my);
      if (d < best_d) {
        best_d = d;
        food_idx = fi;
      }
    }

    if (food_idx < kMaxFood) {
      FoodPellet& target = food_[food_idx];
      const int32_t dx = target.x_um - mx;
      const int32_t dy = target.y_um - my;
      const int32_t bite_reach = geom_.cell_um * 4;
      if (abs_i32(dx) + abs_i32(dy) <= bite_reach) {
        // Eat pellet!
        target.nutrition = 0u;
        f.bite_ticks = 10u;
        f.bubble_burst_rem = 3u;
        f.bubble_burst_cd = 0u;
        const int32_t fx_px = geom_.um_to_px(target.x_um);
        const int32_t fy_px = geom_.um_to_px(target.y_um);
        dirty_.mark_rect_px(fx_px - 6, fy_px - 6, fx_px + 6, fy_px + 6);
        emit_particles(ParticleKind::kSplash, fx_px, fy_px, 2u);
        try_emit_occasional_munch(geom_.um_to_px(mx),
                                  geom_.um_to_px(f.y_um - static_cast<int32_t>(f.half_h_um)) - 10);
      } else {
        steer_x = dx / geom_.cell_um;
        steer_y = dy / geom_.cell_um;
        target_speed = (f.species == SpeciesId::kBass || f.species == SpeciesId::kFlyingFish) ? 13 : 11;
      }
    } else {
      // Gentle wander
      if (f.wander_timer == 0u) {
        f.wander_timer = static_cast<uint8_t>(40u + rng_.next_bound(65u));
        const int32_t turn_bias = ((rng_.next_bound(5u) == 0u) ? -f.facing_x : f.facing_x);
        f.wander_dx = static_cast<int8_t>(turn_bias * rng_.next_range(8, 15));
        f.wander_dy = static_cast<int8_t>(rng_.next_range(-4, 4));
      } else {
        --f.wander_timer;
      }

      steer_x = f.wander_dx;
      steer_y = f.wander_dy;

      // Schooling separation & mild alignment
      const int32_t sep_r = 12 * geom_.cell_um;
      for (size_t oi = 0u; oi < kMaxFish; ++oi) {
        if (oi == idx || !fish_[oi].active) continue;
        const int32_t dx = fish_[oi].x_um - f.x_um;
        const int32_t dy = fish_[oi].y_um - f.y_um;
        const int32_t d = abs_i32(dx) + abs_i32(dy);
        if (d > 0 && d < sep_r) {
          const int32_t push = (sep_r - d) / (geom_.cell_um * 2) + 1;
          steer_x += (dx >= 0) ? -push : push;
          steer_y += (dy >= 0) ? -push : push;
        }
      }

      // Species personality: Clownfish stays cozy near real swaying ASCII kelp!
      if (f.species == SpeciesId::kClownfish) {
        if (f.home_x_um < 0 || f.home_cd == 0u) {
          kelp_.find_nearest_shelter_um(geom_, f.x_um, f.y_um, f.home_x_um, f.home_y_um);
          f.home_cd = 120u;
        } else {
          --f.home_cd;
        }
        if (f.home_x_um >= 0) {
          const int32_t hdx = f.home_x_um - f.x_um;
          const int32_t hdy = f.home_y_um - f.y_um;
          if (abs_i32(hdx) + abs_i32(hdy) > 14 * geom_.cell_um) {
            steer_x += clamp_i32(hdx / (geom_.cell_um * 3), -6, 6);
            steer_y += clamp_i32(hdy / (geom_.cell_um * 3), -4, 4);
          }
        }
      } else if (f.species == SpeciesId::kFlyingFish) {
        // Prefers upper ocean layer
        const int32_t pref_y = (geom_.phys_h_um * 28) / 100;
        steer_y += clamp_i32((pref_y - f.y_um) / (geom_.cell_um * 6), -3, 3);
        target_speed = (f.wing_ticks > 0u) ? 10 : 8;
      } else if (f.species == SpeciesId::kGlowFish) {
        target_speed = 6; // Serene majestic prism centerpiece
      }
    }
  }

  // Soft wall margin avoidance before hitting edges
  const int32_t pad_x = static_cast<int32_t>(f.half_w_um) + geom_.cell_um * 3;
  const int32_t pad_top = static_cast<int32_t>(f.half_h_um) + geom_.cell_um * 6;
  const int32_t pad_bot = seabed_gy_ * geom_.cell_um - static_cast<int32_t>(f.half_h_um) - geom_.cell_um * 4;

  if (f.x_um < pad_x + geom_.cell_um * 8) steer_x += 8;
  if (f.x_um > geom_.phys_w_um - pad_x - geom_.cell_um * 8) steer_x -= 8;
  if (f.y_um < pad_top + geom_.cell_um * 6) steer_y += 6;
  if (f.y_um > pad_bot - geom_.cell_um * 6) steer_y -= 6;

  // 4) Smooth heading & fixed-point velocity integration
  if (steer_x != 0 || steer_y != 0) {
    const int32_t target_ang = atan2_64(steer_y, steer_x);
    int32_t diff = (target_ang - static_cast<int32_t>(f.heading_ang64)) & 63;
    if (diff >= 32) diff -= 64;
    diff = clamp_i32(diff, -3, 3);
    f.heading_ang64 = static_cast<uint8_t>((static_cast<int32_t>(f.heading_ang64) + diff) & 63);
  }

  const int32_t ux = cos64_q8(f.heading_ang64);
  const int32_t uy = sin64_q8(f.heading_ang64);
  if (ux > 36) f.facing_x = 1;
  else if (ux < -36) f.facing_x = -1;

  const int32_t tvx = (ux * target_speed) >> 8;
  const int32_t tvy = (uy * target_speed) >> 8;
  f.vx_q4 = clamp_i16(static_cast<int32_t>(f.vx_q4) + (tvx - static_cast<int32_t>(f.vx_q4)) / 3, -32, 32);
  f.vy_q4 = clamp_i16(static_cast<int32_t>(f.vy_q4) + (tvy - static_cast<int32_t>(f.vy_q4)) / 3, -24, 24);

  const int32_t nx = f.x_um + static_cast<int32_t>(f.vx_q4) * 14;
  const int32_t ny = f.y_um + static_cast<int32_t>(f.vy_q4) * 14;

  if (nx < pad_x || nx > geom_.phys_w_um - pad_x) {
    f.vx_q4 = static_cast<int16_t>(-f.vx_q4 / 2);
    f.facing_x = (nx < pad_x) ? 1 : -1;
    f.heading_ang64 = (f.facing_x >= 0) ? 0u : 32u;
    f.wander_dx = static_cast<int8_t>(f.facing_x * 10);
  }
  f.x_um = clamp_i32(nx, pad_x, geom_.phys_w_um - pad_x);
  f.y_um = clamp_i32(ny, pad_top, pad_bot);

  mark_fish_dirty(f);
}

void AsciiOceanWorld::render_background_strip(const StripRect& sr, uint16_t* dst) const {
  // Pure #000000 transparent prism background
  std::memset(dst, 0, static_cast<size_t>(sr.span_w_px * sr.strip_h_px) * sizeof(uint16_t));

  const int32_t x0_px = sr.x0_px;
  const int32_t y0_px = sr.y0_px;
  const int32_t x1_px = x0_px + sr.span_w_px - 1;
  const int32_t y1_px = y0_px + sr.strip_h_px - 1;
  const int32_t col0  = (x0_px >= 6) ? (((x0_px - 5) / 6) * 6) : 0;

  // Minimalist warm luminous seabed gravel & shells (full 7px rows only, zero bottom clip)
  const int32_t bed_y0 = seabed_gy_ * geom_.cell_px;
  if (y1_px >= bed_y0) {
    static constexpr char kBedChars[8] = {'.', ':', ',', '.', ':', 'o', '.', '@'};
    for (int32_t row_y = bed_y0 + 3; row_y + 7 <= geom_.disp_h_px; row_y += 8) {
      if (row_y + 7 <= y0_px || row_y > y1_px) continue;
      for (int32_t px = col0; px <= x1_px; px += 6) {
        const uint8_t h = cell_coord_hash(px / 6, row_y);
        if ((h & 3u) == 0u) continue;
        const char ch = kBedChars[(h >> 2) & 7u];
        const uint16_t col = (ch == '@') ? ascii_pal_[4] : ascii_pal_[6];
        detail::draw_glyph_5x7(sr, dst, px, row_y, ch, 1, col);
      }
    }
  }

  kelp_.render_strip(geom_, sr, tick_, ascii_pal_, dst);
}

void AsciiOceanWorld::compose_strip(const StripRect& sr, uint16_t* dst) const {
  // Layer 1: Background (#000000 + seabed + swaying kelp)
  render_background_strip(sr, dst);

  // Layer 2: Food pellets
  const uint16_t food_hi = detail::pack_rgb565(255, 246, 178, big_endian_rgb565_);
  const uint16_t food_lo = detail::pack_rgb565(252, 198, 62, big_endian_rgb565_);
  for (size_t i = 0u; i < kMaxFood; ++i) {
    const FoodPellet& p = food_[i];
    if (!p.active || p.nutrition == 0u) continue;
    const int32_t cx = geom_.um_to_px(p.x_um);
    const int32_t cy = geom_.um_to_px(p.y_um);
    if (cy + 6 < sr.y0_px || cy - 6 >= sr.y0_px + sr.strip_h_px) continue;
    const char ch = (p.nutrition >= 2u) ? '+' : '*';
    const uint16_t col = (((tick_ >> 4) & 3u) == 0u) ? food_hi : food_lo;
    detail::draw_glyph_5x7(sr, dst, cx - 2, cy - 3, ch, 1, col);
  }

  // Layer 3: ASCII fish (regular species first, luminous ><(((o> GlowFish on top!)
  for (int pass = 0; pass < 2; ++pass) {
    for (size_t i = 0u; i < kMaxFish; ++i) {
      const FishEntity& f = fish_[i];
      if (!f.active) continue;
      const bool is_glow = (f.species == SpeciesId::kGlowFish);
      if ((pass == 0 && is_glow) || (pass == 1 && !is_glow)) continue;
      const FishVisual vis = make_visual(f);
      const int32_t ax = geom_.um_to_px(f.x_um);
      const int32_t ay = geom_.um_to_px(f.y_um);
      detail::draw_fish_strip(sr, ax, ay, vis,
                              species_pal_[static_cast<size_t>(f.species)],
                              tick_, big_endian_rgb565_, dst);
    }
  }

  // Layer 4: Rising luminous bubbles ON TOP of fish
  for (size_t i = 0u; i < kMaxBubbles; ++i) {
    const BubbleObj& b = bubbles_[i];
    if (!b.active) continue;
    const int32_t cx = geom_.um_to_px(b.x_um);
    const int32_t cy = geom_.um_to_px(b.y_um);
    detail::draw_glow_bubble(sr, cx, cy, b.tier, big_endian_rgb565_, dst);
  }

  // Layer 5: Particles (splash, cut kelp leaves, sporadic *munch* popup)
  const uint16_t c_splash = detail::pack_rgb565(180, 248, 255, big_endian_rgb565_);
  const uint16_t c_leaf   = detail::pack_rgb565(76, 224, 114, big_endian_rgb565_);
  for (size_t i = 0u; i < kMaxParticles; ++i) {
    const Particle& p = particles_[i];
    if (p.life == 0u) continue;
    const int32_t px = static_cast<int32_t>(p.x_px_q4) >> 4;
    const int32_t py = static_cast<int32_t>(p.y_px_q4) >> 4;
    if (p.kind == ParticleKind::kMunchText) {
      detail::draw_munch_popup(sr, px, py, p.life, big_endian_rgb565_, dst);
    } else if (p.kind == ParticleKind::kLeaf) {
      const char ch = ((i & 1u) == 0u) ? ',' : '\'';
      detail::draw_glyph_5x7(sr, dst, px - 2, py - 3, ch, 1, c_leaf);
    } else {
      detail::plot_clip(sr, dst, px, py, c_splash);
      if (p.life > 5u) detail::plot_clip(sr, dst, px + 1, py, c_splash);
    }
  }
}

uint32_t AsciiOceanWorld::render_frame(uint16_t* strip_buf_a,
                                       uint16_t* strip_buf_b,
                                       StripSubmitFn cb,
                                       void* user,
                                       bool force_full) {
  if (strip_buf_a == nullptr || cb == nullptr) return 0u;

  const int32_t sc_cnt = min_i32(geom_.strip_count(), kMaxStrips);
  const uint64_t dirty_mask = dirty_.strip_mask();
  uint32_t submitted = 0u;
  uint16_t* cur_buf = strip_buf_a;
  const bool ping_pong = (strip_buf_b != nullptr);

  for (int32_t s = 0; s < sc_cnt; ++s) {
    if (!force_full && ((dirty_mask & (1ULL << s)) == 0ULL)) continue;
    const int32_t y0 = s * geom_.strip_h_px;
    const int32_t sh = min_i32(geom_.strip_h_px, geom_.disp_h_px - y0);
    int32_t x0 = 0;
    int32_t x1 = geom_.disp_w_px - 1;
    if (!force_full) {
      const DirtyColSpan& span = dirty_.col_span(s);
      if (!span.is_dirty()) continue;
      x0 = static_cast<int32_t>(span.min_x) & ~1;
      x1 = min_i32(geom_.disp_w_px - 1, static_cast<int32_t>(span.max_x) | 1);
    }
    const int32_t span_w = x1 - x0 + 1;
    const StripRect sr{x0, y0, span_w, sh};
    compose_strip(sr, cur_buf);
    cb(s, x0, y0, span_w, sh, cur_buf, user);
    ++submitted;
    if (ping_pong) cur_buf = (cur_buf == strip_buf_a) ? strip_buf_b : strip_buf_a;
  }

  dirty_.clear();
  return submitted;
}

OceanStats AsciiOceanWorld::stats() const {
  OceanStats st{};
  st.tick = tick_;
  st.paused = paused_;
  for (size_t i = 0u; i < kMaxFish; ++i)      if (fish_[i].active) ++st.fish_count;
  for (size_t i = 0u; i < kMaxFood; ++i)      if (food_[i].active) ++st.food_count;
  for (size_t i = 0u; i < kMaxBubbles; ++i)   if (bubbles_[i].active) ++st.bubble_count;
  for (size_t i = 0u; i < kMaxParticles; ++i) if (particles_[i].life > 0u) ++st.particle_count;
  return st;
}

} // namespace ascii_ocean
