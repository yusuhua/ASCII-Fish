/**
 * @file ocean_world.hpp
 * @brief Standalone pure-integer ASCII Ocean ecosystem simulation & strip renderer.
 *
 * Self-contained open-source engine featuring:
 *   - Pure `#000000` prism-transparent background + luminous seabed gravel (`. : , o @`)
 *   - 10 columns of dynamic swaying & trimmable ASCII kelp
 *   - Iconic luminous glowing cyan `><(((o>` fish + 4 multi-stage ASCII fish species
 *   - Schooling, kelp sheltering, startle dash, mouth-anchored foraging, bubble bursts,
 *     and sporadic luminous `*munch*` popups
 *   - Incremental dirty-strip + dirty-column-span ping-pong DMA rendering
 */

#ifndef ASCII_OCEAN_OCEAN_WORLD_HPP
#define ASCII_OCEAN_OCEAN_WORLD_HPP

#include <cstddef>
#include <cstdint>

#include "ascii_ocean/math.hpp"
#include "ascii_ocean/types.hpp"

namespace ascii_ocean {

/**
 * @brief Single swaying & trimmable ASCII ocean kelp stalk.
 */
struct KelpColumn {
  uint8_t  gx           = 0u;
  uint8_t  base_gy      = 0u;
  uint8_t  height_cells = 0u;
  uint8_t  max_cells    = 0u;
  uint16_t grow_sec     = 0u; ///< Elapsed seconds toward next growth step
};

/**
 * @brief 10-column swaying ocean kelp field.
 */
class KelpField {
 public:
  void reset(const BoardGeometry& geom, int32_t seabed_gy);
  void tick(const BoardGeometry& geom, uint32_t tick, bool allow_growth, DirtyTracker& dirty);
  int32_t trim(const BoardGeometry& geom, int32_t gx, int32_t gy, int32_t r, DirtyTracker& dirty);

  bool find_nearest_shelter_um(const BoardGeometry& geom, int32_t x_um, int32_t y_um,
                               int32_t& out_x_um, int32_t& out_y_um) const;

  void render_strip(const BoardGeometry& geom, const StripRect& sr, uint32_t tick,
                    const uint16_t ascii_pal[12], uint16_t* dst) const;

  const KelpColumn& column(size_t idx) const { return cols_[idx]; }

 private:
  KelpColumn cols_[kKelpColumns]{};
};

/**
 * @brief Runtime telemetry summary for `AsciiOceanWorld`.
 */
struct OceanStats {
  uint32_t tick           = 0u;
  uint8_t  fish_count     = 0u;
  uint8_t  food_count     = 0u;
  uint8_t  bubble_count   = 0u;
  uint8_t  particle_count = 0u;
  bool     paused         = false;
};

/**
 * @brief Top-level ASCII Ocean world simulation and incremental strip renderer.
 */
class AsciiOceanWorld {
 public:
  void init(const BoardGeometry& geom = BoardGeometry::default_240x240(),
            uint32_t rng_seed = 0xF154A5C1u,
            bool big_endian_rgb565 = true);

  void reset_default();

  void step_frame();

  uint32_t render_frame(uint16_t* strip_buf_a,
                        uint16_t* strip_buf_b,
                        StripSubmitFn cb,
                        void* user,
                        bool force_full = false);

  /**
   * @brief Spawn an ASCII fish at `(x_px, y_px)` (pass `-1` for automatic open water).
   * @return True if spawned; false if fish pool is full.
   */
  bool spawn_fish(SpeciesId species, LifeStage stage,
                  int32_t x_px = -1, int32_t y_px = -1);

  void clear_fish();

  /**
   * @brief Drop floating/sinking ASCII food pellets (`*`) around `(x_px, y_px)`.
   * @return Number of pellets spawned.
   */
  uint8_t drop_food_px(int32_t x_px, int32_t y_px, uint8_t count = 3u);

  /**
   * @brief Poke the ocean at `(x_px, y_px)` to splash water and startle nearby fish.
   */
  void poke_water_px(int32_t x_px, int32_t y_px, int32_t radius_px = 52);

  /**
   * @brief Trim swaying kelp stalks near `(x_px, y_px)` within `radius_cells`.
   * @return Total kelp cells trimmed.
   */
  int32_t trim_kelp_px(int32_t x_px, int32_t y_px, int32_t radius_cells = 6);

  void set_paused(bool paused) { paused_ = paused; }
  bool is_paused() const { return paused_; }
  void set_kelp_growth(bool enabled) { kelp_growth_enabled_ = enabled; }
  void mark_all_dirty() { dirty_.mark_all(); }

  const BoardGeometry& geometry() const { return geom_; }
  OceanStats stats() const;

 private:
  struct FishEntity {
    bool      active           = false;
    SpeciesId species          = SpeciesId::kGlowFish;
    LifeStage stage            = LifeStage::kAdult;
    int32_t   x_um             = 0;
    int32_t   y_um             = 0;
    int16_t   vx_q4            = 0;
    int16_t   vy_q4            = 0;
    uint16_t  half_w_um        = 1200u;
    uint16_t  half_h_um        = 600u;
    int8_t    facing_x         = 1;
    uint8_t   heading_ang64    = 0u;
    uint8_t   anim_frame       = 0u;
    uint8_t   anim_accum       = 0u;
    uint8_t   wave_phase       = 0u;
    uint8_t   wave_amp         = 2u;
    uint8_t   blink_ticks      = 0u;
    uint16_t  blink_cd         = 90u;
    uint8_t   bite_ticks       = 0u;
    uint8_t   startle_ticks    = 0u;
    int8_t    startle_dx       = 0;
    int8_t    startle_dy       = 0;
    uint8_t   wander_timer     = 0u;
    int8_t    wander_dx        = 12;
    int8_t    wander_dy        = 0;
    uint8_t   bubble_burst_rem = 0u;
    uint8_t   bubble_burst_cd  = 0u;
    uint8_t   bubble_idle_cd   = 60u;
    uint8_t   wing_ticks       = 0u;
    uint16_t  wing_cd          = 120u;
    int32_t   home_x_um        = -1;
    int32_t   home_y_um        = -1;
    uint8_t   home_cd          = 0u;
  };

  struct FoodPellet {
    bool     active    = false;
    int32_t  x_um      = 0;
    int32_t  y_um      = 0;
    int16_t  vx_q4     = 0;
    int16_t  vy_q4     = 0;
    uint8_t  nutrition = 1u;
    uint16_t life      = 0u;
  };

  struct BubbleObj {
    bool     active = false;
    int32_t  x_um   = 0;
    int32_t  y_um   = 0;
    int16_t  vy_q4  = -12;
    uint8_t  tier   = 0u;
    uint16_t life   = 0u;
  };

  enum class ParticleKind : uint8_t {
    kSplash    = 0,
    kLeaf      = 1,
    kMunchText = 2,
  };

  struct Particle {
    ParticleKind kind     = ParticleKind::kSplash;
    uint8_t      life     = 0u;
    int16_t      x_px_q4  = 0;
    int16_t      y_px_q4  = 0;
    int8_t       vx_px_q4 = 0;
    int8_t       vy_px_q4 = 0;
  };

  void bake_palettes();
  void step_fish(size_t idx);
  void step_food();
  void step_bubbles();
  void step_particles();

  void spawn_bubble(int32_t x_um, int32_t y_um, uint8_t tier);
  void emit_particles(ParticleKind kind, int32_t x_px, int32_t y_px, uint8_t count);
  void try_emit_occasional_munch(int32_t x_px, int32_t y_px);

  void get_mouth_um(const FishEntity& f, int32_t& mx, int32_t& my) const;
  FishVisual make_visual(const FishEntity& f) const;
  void mark_fish_dirty(const FishEntity& f);
  void mark_particle_dirty(const Particle& p);

  void render_background_strip(const StripRect& sr, uint16_t* dst) const;
  void compose_strip(const StripRect& sr, uint16_t* dst) const;

  BoardGeometry geom_{};
  XorShift32    rng_{};
  DirtyTracker  dirty_{};
  KelpField     kelp_{};

  FishEntity    fish_[kMaxFish]{};
  FoodPellet    food_[kMaxFood]{};
  BubbleObj     bubbles_[kMaxBubbles]{};
  Particle      particles_[kMaxParticles]{};

  uint16_t      ascii_pal_[12]{};
  uint16_t      species_pal_[static_cast<size_t>(SpeciesId::kCount)][16]{};

  int32_t       seabed_gy_           = 114;
  uint32_t      tick_                = 0u;
  uint32_t      last_munch_tick_     = 0u;
  uint8_t       particle_cursor_     = 0u;
  bool          big_endian_rgb565_   = true;
  bool          paused_              = false;
  bool          kelp_growth_enabled_ = true;
};

} // namespace ascii_ocean

#endif /* ASCII_OCEAN_OCEAN_WORLD_HPP */
