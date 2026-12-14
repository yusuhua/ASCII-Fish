/**
 * @file main.cpp
 * @brief Entry point, 30 FPS ASCII Ocean loop, NVS orientation persistence, and serial CLI.
 */

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "af_board.h"
#include "af_display.h"
#include "ascii_ocean/ocean_world.hpp"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch.h"
#include "esp_lcd_touch_cst816s.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#if defined(CONFIG_AF_DEBUG_SERIAL) && (CONFIG_AF_DEBUG_SERIAL == 1)
#define AF_DEBUG_SERIAL 1
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#else
#define AF_DEBUG_SERIAL 0
#endif

namespace {

static const char *const TAG = "AF_MAIN";

constexpr uint32_t kTaskStackBytes  = 4096U;
constexpr UBaseType_t kTaskPriority = 4U;
constexpr uint32_t kFramePeriodMs   = 33U; // ~30 FPS
constexpr uint8_t kOrientConfigVersion = 3U;

static StackType_t                  s_task_stack[kTaskStackBytes];
static StaticTask_t                 s_task_tcb;
static ascii_ocean::AsciiOceanWorld s_ocean;
static bool                         s_force_full_next = true;
static i2c_master_bus_handle_t      s_touch_i2c_bus = nullptr;
static esp_lcd_panel_io_handle_t    s_touch_io = nullptr;
static esp_lcd_touch_handle_t      s_touch = nullptr;
static StaticSemaphore_t            s_touch_sem_buffer;
static SemaphoreHandle_t            s_touch_sem = nullptr;
static int                          s_feed_button_candidate = 1;
static int                          s_feed_button_stable = 1;
static int64_t                      s_feed_button_candidate_since_us = 0;
static bool                         s_touch_active = false;
static bool                         s_touch_dragging = false;
static int32_t                      s_touch_start_x = 0;
static int32_t                      s_touch_start_y = 0;
static int32_t                      s_touch_last_x = 0;
static int32_t                      s_touch_last_y = 0;

constexpr int64_t kFeedButtonDebounceUs = 40000;
constexpr int32_t kTouchDragThresholdPx = 12;

struct TouchOrientation {
  bool swap_xy;
  bool mirror_x;
  bool mirror_y;
};

TouchOrientation touch_orientation(af_orient_e orient) {
  switch (orient) {
    case AF_ORIENT_ROT_180:
      return {false, true, true};
    case AF_ORIENT_PRISM_Y:
      return {false, false, true};
    case AF_ORIENT_PRISM_X:
      return {false, true, false};
    case AF_ORIENT_ROT_90:
      return {true, true, false};
    case AF_ORIENT_ROT_270:
      return {true, false, true};
    case AF_ORIENT_PRISM_90_Y:
      return {true, false, false};
    case AF_ORIENT_PRISM_90_X:
      return {true, true, true};
    case AF_ORIENT_NORMAL:
    default:
      return {false, false, false};
  }
}

void set_touch_orientation(af_orient_e orient) {
  if (s_touch == nullptr) return;
  const TouchOrientation flags = touch_orientation(orient);
  ESP_ERROR_CHECK(esp_lcd_touch_set_swap_xy(s_touch, flags.swap_xy));
  ESP_ERROR_CHECK(esp_lcd_touch_set_mirror_x(s_touch, flags.mirror_x));
  ESP_ERROR_CHECK(esp_lcd_touch_set_mirror_y(s_touch, flags.mirror_y));
}

void touch_interrupt_callback(esp_lcd_touch_handle_t /*touch*/) {
  BaseType_t higher_priority_task_woken = pdFALSE;
  (void)xSemaphoreGiveFromISR(s_touch_sem, &higher_priority_task_woken);
  if (higher_priority_task_woken == pdTRUE) {
    portYIELD_FROM_ISR();
  }
}

void init_touch(af_orient_e orient) {
  s_touch_sem = xSemaphoreCreateBinaryStatic(&s_touch_sem_buffer);
  ESP_ERROR_CHECK(s_touch_sem == nullptr ? ESP_ERR_NO_MEM : ESP_OK);

  i2c_master_bus_config_t bus_config{};
  bus_config.i2c_port = I2C_NUM_0;
  bus_config.sda_io_num = static_cast<gpio_num_t>(AF_BOARD_PIN_TOUCH_SDA);
  bus_config.scl_io_num = static_cast<gpio_num_t>(AF_BOARD_PIN_TOUCH_SCL);
  bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
  bus_config.glitch_ignore_cnt = 7;
  bus_config.flags.enable_internal_pullup = true;
  ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &s_touch_i2c_bus));

  esp_lcd_panel_io_i2c_config_t io_config{};
  io_config.dev_addr = ESP_LCD_TOUCH_IO_I2C_CST816S_ADDRESS;
  io_config.scl_speed_hz = 100000;
  io_config.control_phase_bytes = 1;
  io_config.lcd_cmd_bits = 8;
  io_config.lcd_param_bits = 0;
  io_config.flags.disable_control_phase = 1;
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(s_touch_i2c_bus, &io_config, &s_touch_io));

  const TouchOrientation flags = touch_orientation(orient);
  esp_lcd_touch_config_t touch_config{};
  touch_config.x_max = AF_BOARD_LCD_W_PX - 1U;
  touch_config.y_max = AF_BOARD_LCD_H_PX - 1U;
  touch_config.rst_gpio_num = static_cast<gpio_num_t>(AF_BOARD_PIN_TOUCH_RST);
  touch_config.int_gpio_num = static_cast<gpio_num_t>(AF_BOARD_PIN_TOUCH_INT);
  touch_config.levels.reset = 0;
  touch_config.levels.interrupt = 0;
  touch_config.flags.swap_xy = flags.swap_xy;
  touch_config.flags.mirror_x = flags.mirror_x;
  touch_config.flags.mirror_y = flags.mirror_y;
  touch_config.interrupt_callback = touch_interrupt_callback;
  ESP_ERROR_CHECK(esp_lcd_touch_new_i2c_cst816s(s_touch_io, &touch_config, &s_touch));
}

void trim_kelp_along_segment(int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
  const int32_t dx = x1 - x0;
  const int32_t dy = y1 - y0;
  const int32_t distance = (abs(dx) > abs(dy)) ? abs(dx) : abs(dy);
  const int32_t steps = (distance + 5) / 6;
  const int32_t sample_count = (steps > 0) ? steps : 1;
  for (int32_t i = 0; i <= sample_count; ++i) {
    const int32_t x = x0 + (dx * i) / sample_count;
    const int32_t y = y0 + (dy * i) / sample_count;
    (void)s_ocean.trim_kelp_px(x, y, 4);
  }
}

void process_touch_point(int32_t x, int32_t y) {
  const auto& geom = s_ocean.geometry();
  x = (x < 0) ? 0 : (x >= geom.disp_w_px ? geom.disp_w_px - 1 : x);
  y = (y < 0) ? 0 : (y >= geom.disp_h_px ? geom.disp_h_px - 1 : y);

  if (!s_touch_active) {
    s_touch_active = true;
    s_touch_dragging = false;
    s_touch_start_x = x;
    s_touch_start_y = y;
    s_touch_last_x = x;
    s_touch_last_y = y;
    return;
  }

  const int32_t from_start_x = x - s_touch_start_x;
  const int32_t from_start_y = y - s_touch_start_y;
  if (!s_touch_dragging &&
      ((from_start_x * from_start_x + from_start_y * from_start_y) >=
       (kTouchDragThresholdPx * kTouchDragThresholdPx))) {
    s_touch_dragging = true;
    trim_kelp_along_segment(s_touch_start_x, s_touch_start_y, x, y);
  } else if (s_touch_dragging) {
    trim_kelp_along_segment(s_touch_last_x, s_touch_last_y, x, y);
  }
  s_touch_last_x = x;
  s_touch_last_y = y;
}

void finish_touch_gesture() {
  if (s_touch_active && !s_touch_dragging) {
    s_ocean.poke_water_px(s_touch_last_x, s_touch_last_y, 56);
  }
  s_touch_active = false;
  s_touch_dragging = false;
}

void poll_touch_events() {
  if ((s_touch == nullptr) || (xSemaphoreTake(s_touch_sem, 0) != pdTRUE)) return;

  ESP_ERROR_CHECK(esp_lcd_touch_read_data(s_touch));
  esp_lcd_touch_point_data_t point[1]{};
  uint8_t point_count = 0U;
  ESP_ERROR_CHECK(esp_lcd_touch_get_data(s_touch, point, &point_count, 1U));
  if (point_count > 0U) {
    process_touch_point(static_cast<int32_t>(point[0].x),
                        static_cast<int32_t>(point[0].y));
  } else {
    finish_touch_gesture();
  }
}

void init_feed_button() {
  const gpio_config_t config = {
      .pin_bit_mask = (1ULL << AF_BOARD_PIN_FEED_BUTTON),
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_ENABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  ESP_ERROR_CHECK(gpio_config(&config));
  s_feed_button_stable = gpio_get_level((gpio_num_t)AF_BOARD_PIN_FEED_BUTTON);
  s_feed_button_candidate = s_feed_button_stable;
  s_feed_button_candidate_since_us = esp_timer_get_time();
}

void poll_feed_button() {
  const int level = gpio_get_level((gpio_num_t)AF_BOARD_PIN_FEED_BUTTON);
  const int64_t now_us = esp_timer_get_time();
  if (level != s_feed_button_candidate) {
    s_feed_button_candidate = level;
    s_feed_button_candidate_since_us = now_us;
  } else if ((level != s_feed_button_stable) &&
             ((now_us - s_feed_button_candidate_since_us) >= kFeedButtonDebounceUs)) {
    s_feed_button_stable = level;
    if (s_feed_button_stable == 0) {
      const auto& geom = s_ocean.geometry();
      (void)s_ocean.drop_food_px(geom.disp_w_px / 2, 18, 3u);
    }
  }
}

/* ========================================================================== */
/* NVS Orientation Persistence                                                */
/* ========================================================================== */

af_orient_e load_saved_orient() {
  nvs_handle_t h = 0;
  if (nvs_open("af_cfg", NVS_READWRITE, &h) != ESP_OK) {
    return AF_ORIENT_DEFAULT;
  }

  uint8_t version = 0U;
  const esp_err_t version_err = nvs_get_u8(h, "orient_rev", &version);
  const bool needs_migration =
      (version_err == ESP_ERR_NVS_NOT_FOUND) ||
      ((version_err == ESP_OK) && (version < kOrientConfigVersion));
  if ((version_err != ESP_OK) && (version_err != ESP_ERR_NVS_NOT_FOUND)) {
    ESP_LOGW(TAG, "Failed to read orientation version: 0x%" PRIx32,
             static_cast<uint32_t>(version_err));
    nvs_close(h);
    return AF_ORIENT_DEFAULT;
  }

  uint8_t val = static_cast<uint8_t>(AF_ORIENT_DEFAULT);
  const esp_err_t err = nvs_get_u8(h, "orient", &val);
  const bool has_saved_orient =
      (err == ESP_OK) && (val < static_cast<uint8_t>(AF_ORIENT_COUNT));
  af_orient_e orient = has_saved_orient ? static_cast<af_orient_e>(val)
                                        : AF_ORIENT_DEFAULT;

  if (needs_migration) {
    const bool legacy_unversioned =
        (version_err == ESP_ERR_NVS_NOT_FOUND) &&
        ((orient == AF_ORIENT_ROT_90) || (orient == AF_ORIENT_ROT_270));
    const bool previous_default =
        (version_err == ESP_OK) &&
        (((version == 1U) && (orient == AF_ORIENT_ROT_180)) ||
         ((version == 2U) && (orient == AF_ORIENT_ROT_90)));
    if (has_saved_orient && (legacy_unversioned || previous_default)) {
      orient = AF_ORIENT_DEFAULT;
      ESP_ERROR_CHECK(nvs_set_u8(h, "orient", static_cast<uint8_t>(orient)));
    }
    esp_err_t migration_err = nvs_set_u8(h, "orient_rev", kOrientConfigVersion);
    if (migration_err == ESP_OK) {
      migration_err = nvs_commit(h);
    }
    if (migration_err != ESP_OK) {
      ESP_LOGW(TAG, "Failed to migrate orientation settings: 0x%" PRIx32,
               static_cast<uint32_t>(migration_err));
    }
  }

  nvs_close(h);
  return orient;
}

void save_orient(af_orient_e orient) {
  nvs_handle_t h = 0;
  if (nvs_open("af_cfg", NVS_READWRITE, &h) != ESP_OK) return;
  if (nvs_set_u8(h, "orient", static_cast<uint8_t>(orient)) == ESP_OK) {
    (void)nvs_commit(h);
  }
  nvs_close(h);
}

/* ========================================================================== */
/* Strip DMA Submission Callback                                              */
/* ========================================================================== */

void on_strip_ready(int32_t /*strip_idx*/, int32_t x0_px, int32_t y0_px,
                    int32_t w_px, int32_t h_px, const uint16_t* pixels,
                    void* /*user*/) {
  (void)af_display_submit_strip(static_cast<uint16_t>(x0_px),
                                static_cast<uint16_t>(y0_px),
                                static_cast<uint16_t>(w_px),
                                static_cast<uint16_t>(h_px),
                                pixels);
}

/* ========================================================================== */
/* Optional Interactive USB Serial JTAG Demo Console                          */
/* ========================================================================== */

#if AF_DEBUG_SERIAL

constexpr size_t kCliLineMax = 96U;
static char   s_cli_line[kCliLineMax];
static size_t s_cli_len = 0U;
static bool   s_usj_ready = false;

void init_serial_cli() {
  if (s_usj_ready) return;
  if (!usb_serial_jtag_is_driver_installed()) {
    usb_serial_jtag_driver_config_t cfg = {
        .tx_buffer_size = 1024U,
        .rx_buffer_size = 256U,
    };
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) return;
  }
  usb_serial_jtag_vfs_use_driver();
  usb_serial_jtag_vfs_set_tx_line_endings(ESP_LINE_ENDINGS_CRLF);
  s_usj_ready = true;
}

void print_help() {
  std::printf(
      "\n--- ascii-fish Interactive Console ---\n"
      "  help                  Show this command list\n"
      "  feed [x] [y]          Drop ASCII food pellets (*)\n"
      "  poke [x] [y]          Poke water and startle fish\n"
      "  trim [x] [y] [r]      Trim swaying ASCII kelp\n"
      "  spawn <0..4> [1..3]   Spawn fish (0=Glow 1=Gold 2=Clown 3=Bass 4=Fly, stage 1..3)\n"
      "  orient <0..7>         Set & save orientation (0=previous view + 90deg CW)\n"
      "  pause                 Toggle simulation pause\n"
      "  reset                 Reset ocean to default fish & kelp\n"
      "  stats                 Print frame timing, entities & free heap\n\n");
}

void handle_cli_command(char* line) {
  char* argv[6]{};
  int argc = 0;
  char* tok = std::strtok(line, " \t\r\n");
  while (tok != nullptr && argc < 6) {
    argv[argc++] = tok;
    tok = std::strtok(nullptr, " \t\r\n");
  }
  if (argc == 0) return;

  if (std::strcmp(argv[0], "help") == 0 || std::strcmp(argv[0], "?") == 0) {
    print_help();
  } else if (std::strcmp(argv[0], "feed") == 0) {
    const int32_t x = (argc >= 2) ? static_cast<int32_t>(std::atoi(argv[1])) : -1;
    const int32_t y = (argc >= 3) ? static_cast<int32_t>(std::atoi(argv[2])) : 18;
    const uint8_t n = s_ocean.drop_food_px(x, y, 3u);
    std::printf("Dropped %" PRIu8 " food pellets\n", n);
  } else if (std::strcmp(argv[0], "poke") == 0) {
    const int32_t x = (argc >= 2) ? static_cast<int32_t>(std::atoi(argv[1])) : 120;
    const int32_t y = (argc >= 3) ? static_cast<int32_t>(std::atoi(argv[2])) : 120;
    s_ocean.poke_water_px(x, y, 56);
    std::printf("Poked water at (%" PRId32 ", %" PRId32 ")\n", x, y);
  } else if (std::strcmp(argv[0], "trim") == 0) {
    const int32_t x = (argc >= 2) ? static_cast<int32_t>(std::atoi(argv[1])) : 120;
    const int32_t y = (argc >= 3) ? static_cast<int32_t>(std::atoi(argv[2])) : 170;
    const int32_t r = (argc >= 4) ? static_cast<int32_t>(std::atoi(argv[3])) : 8;
    const int32_t cut = s_ocean.trim_kelp_px(x, y, r);
    std::printf("Trimmed %" PRId32 " kelp cells\n", cut);
  } else if (std::strcmp(argv[0], "spawn") == 0) {
    const int sp_i = (argc >= 2) ? std::atoi(argv[1]) : 1;
    const int st_i = (argc >= 3) ? std::atoi(argv[2]) : 2;
    if (sp_i < 0 || sp_i >= static_cast<int>(ascii_ocean::SpeciesId::kCount)) {
      std::printf("Invalid species (0..4)\n");
      return;
    }
    const auto sp = static_cast<ascii_ocean::SpeciesId>(sp_i);
    const auto st = static_cast<ascii_ocean::LifeStage>(
        ascii_ocean::clamp_i32(st_i, 1, 3));
    const bool ok = s_ocean.spawn_fish(sp, st);
    std::printf("%s species=%d stage=%d\n", ok ? "Spawned" : "Fish pool full:", sp_i, st_i);
  } else if (std::strcmp(argv[0], "orient") == 0) {
    if (argc < 2) {
      std::printf("Current orient=%" PRIu32 " (0..7)\n",
                  static_cast<uint32_t>(af_display_get_orient()));
      return;
    }
    const int o = std::atoi(argv[1]);
    if (o < 0 || o >= static_cast<int>(AF_ORIENT_COUNT)) {
      std::printf("Invalid orient (0..7)\n");
      return;
    }
    const auto orient = static_cast<af_orient_e>(o);
    if (af_display_set_orient(orient) == ESP_OK) {
      save_orient(orient);
      set_touch_orientation(orient);
      s_force_full_next = true;
      std::printf("Orient set & saved to %d\n", o);
    }
  } else if (std::strcmp(argv[0], "pause") == 0) {
    s_ocean.set_paused(!s_ocean.is_paused());
    std::printf("Paused=%s\n", s_ocean.is_paused() ? "true" : "false");
  } else if (std::strcmp(argv[0], "reset") == 0) {
    s_ocean.reset_default();
    s_force_full_next = true;
    std::printf("ASCII Ocean reset\n");
  } else if (std::strcmp(argv[0], "stats") == 0) {
    af_display_stats_t ds{};
    (void)af_display_get_stats(&ds);
    const ascii_ocean::OceanStats os = s_ocean.stats();
    std::printf("tick=%" PRIu32 " frames=%" PRIu32 " strips=%" PRIu16
                " frame_us=%" PRIu32 " dma_wait_us=%" PRIu32
                " fish=%" PRIu8 " food=%" PRIu8 " bub=%" PRIu8 " part=%" PRIu8
                " heap=%" PRIu32 " B\n",
                os.tick, ds.frames_rendered, ds.last_strips,
                ds.last_frame_us, ds.last_dma_wait_us,
                os.fish_count, os.food_count, os.bubble_count, os.particle_count,
                static_cast<uint32_t>(esp_get_free_heap_size()));
  } else {
    std::printf("Unknown command '%s'. Type 'help'.\n", argv[0]);
  }
}

void poll_serial_cli() {
  if (!s_usj_ready) return;
  uint8_t rx[32];
  const int n = usb_serial_jtag_read_bytes(rx, sizeof(rx), 0);
  if (n <= 0) return;

  for (int i = 0; i < n; ++i) {
    const char ch = static_cast<char>(rx[i]);
    if (ch == '\r' || ch == '\n') {
      if (s_cli_len > 0U) {
        s_cli_line[s_cli_len] = '\0';
        handle_cli_command(s_cli_line);
        s_cli_len = 0U;
      }
    } else if (ch == '\b' || ch == 0x7F) {
      if (s_cli_len > 0U) --s_cli_len;
    } else if (ch >= 0x20 && ch <= 0x7E && (s_cli_len + 1U) < kCliLineMax) {
      s_cli_line[s_cli_len++] = ch;
    }
  }
}

#endif /* AF_DEBUG_SERIAL */

/* ========================================================================== */
/* 30 FPS Main Ocean Loop                                                     */
/* ========================================================================== */

void ocean_task(void* /*arg*/) {
  uint16_t* dma_a = nullptr;
  uint16_t* dma_b = nullptr;
  uint32_t max_px = 0U;
  ESP_ERROR_CHECK(af_display_get_dma_buffers(&dma_a, &dma_b, &max_px));

#if AF_DEBUG_SERIAL
  init_serial_cli();
  ESP_LOGI(TAG, "ascii-fish ocean running @ 30 FPS (free heap=%" PRIu32 " B) | Type 'help'",
           static_cast<uint32_t>(esp_get_free_heap_size()));
#endif

  while (true) {
    const TickType_t t0 = xTaskGetTickCount();

#if AF_DEBUG_SERIAL
    poll_serial_cli();
#endif
    poll_feed_button();
    poll_touch_events();

    s_ocean.step_frame();

    if (af_display_begin_frame(100U) == ESP_OK) {
      (void)s_ocean.render_frame(dma_a, dma_b, &on_strip_ready, nullptr, s_force_full_next);
      s_force_full_next = false;
      (void)af_display_end_frame();
    }

    const TickType_t elapsed = xTaskGetTickCount() - t0;
    const TickType_t period = pdMS_TO_TICKS(kFramePeriodMs);
    if (elapsed < period) {
      vTaskDelay(period - elapsed);
    } else {
      vTaskDelay(1);
    }
  }
}

} // namespace

extern "C" void app_main(void) {
#if !AF_DEBUG_SERIAL
  esp_log_level_set("*", ESP_LOG_NONE);
#endif

  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    err = nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);

  init_feed_button();

  af_display_config_t disp_cfg{};
  disp_cfg.use_custom_orient = true;
  disp_cfg.initial_orient = load_saved_orient();
  ESP_ERROR_CHECK(af_display_init(&disp_cfg));

  af_display_info_t info{};
  ESP_ERROR_CHECK(af_display_get_info(&info));

  ascii_ocean::BoardGeometry geom = ascii_ocean::BoardGeometry::default_240x240();
  geom.disp_w_px = static_cast<int32_t>(info.disp_w_px);
  geom.disp_h_px = static_cast<int32_t>(info.disp_h_px);
  geom.phys_w_um = static_cast<int32_t>(info.phys_w_um);
  geom.phys_h_um = static_cast<int32_t>(info.phys_h_um);
  geom.strip_h_px = static_cast<int32_t>(info.strip_h_px);

  s_ocean.init(geom, esp_random(), info.rgb565_big_endian);
  init_touch(disp_cfg.initial_orient);
  s_force_full_next = true;

  const TaskHandle_t handle = xTaskCreateStatic(
      &ocean_task,
      "af_ocean",
      kTaskStackBytes,
      nullptr,
      kTaskPriority,
      s_task_stack,
      &s_task_tcb);
  if (handle == nullptr) {
    ESP_LOGE(TAG, "Failed to start af_ocean task");
    ESP_ERROR_CHECK(ESP_FAIL);
  }
}
