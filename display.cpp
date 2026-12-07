#include "comm.h"
#include "compare/c6502.h"
#include "nc2000.h"
#include "console.h"
#include "display.h"
#include "lcdstripe/lcdpainter.h"
#include "cpu_loop.h"
#include "state.h"
#include "tc800/tc800_bridge.h"
#include <algorithm>
#include <cmath>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

extern nc2k_states_t nc2k_states;

uint8_t lcd_buf[SCREEN_WIDTH * SCREEN_HEIGHT / 8*2];

unsigned char *lcd_effect_buffer = nullptr; //cannot be preallocated, because size is from options
SDL_Texture *lcd_texture = nullptr;

// Runtime LCD appearance & contrast simulation settings
bool lcd_pixel_gap_enabled = true;
bool lcd_follow_system_brightness = true;
double lcd_contrast_offset = 0.0; // [-1.0, +1.0]
static double lcd_stripe_alpha_scale = 1.0;
static bool lcd_snap_next_frame = false;
static bool lcd_last_on_state = false;

// 1000Hz (1ms) 3rd-order critically-damped physical STN LCD luminance filter.
// Sampling every 1ms eliminates beat-frequency aliasing against WQX 72/73.8/147.6/216Hz refresh,
// while 3rd-order rolloff (-18 dB/oct) suppresses software grayscale flicker with far less motion
// blur than a 1st-order filter—and with zero heuristic false-positives during scrolling/panning.
static constexpr int LCD_PIXELS = SCREEN_WIDTH * SCREEN_HEIGHT;
static float lcd_stage1[LCD_PIXELS];
static float lcd_stage2[LCD_PIXELS];
static float lcd_stage3[LCD_PIXELS];
static uint8_t lcd_prev_raw_buf[SCREEN_WIDTH * SCREEN_HEIGHT / 8 * 2];
static uint8_t lcd_prev_tc800_gray[LCD_PIXELS];
static bool lcd_prev_grey_mode = false;
static bool lcd_prev_tc800_mode = false;
static bool lcd_filter_initialized = false;
static bool lcd_filter_settled = false;
static double lcd_prev_effective_contrast = 0.0;
static double lcd_latency_tau_ms = 45.0; // default 50% -> 45ms physical time constant (~78ms step t90)
static u64_t last_step_tick = 0;

double lcd_get_stripe_alpha_scale() {
  return lcd_stripe_alpha_scale;
}

static inline unsigned char clamp_u8(double v) {
  if (v <= 0.0) return 0;
  if (v >= 255.0) return 255;
  return (unsigned char)std::lround(v);
}

// Piecewise-linear mapping from smoothed pixel luminance L to gap-shadow luminance,
// matching the exact 4-level shadow table at discrete levels 0..3 with smooth interpolation in between.
static inline float map_luma_to_shadow(float luma, const unsigned char colors[4], const unsigned char shadows[4]) {
  if (luma >= (float)colors[0]) return (float)shadows[0];
  if (luma <= (float)colors[3]) return (float)shadows[3];
  for (int k = 0; k < 3; ++k) {
    float hi = (float)colors[k];
    float lo = (float)colors[k + 1];
    if (luma >= lo) {
      float span = hi - lo;
      if (span <= 0.001f) return (float)shadows[k];
      float t = (hi - luma) / span;
      return (float)shadows[k] + ((float)shadows[k + 1] - (float)shadows[k]) * t;
    }
  }
  return (float)shadows[3];
}

// Read emulated WQX OS system brightness setting:
//   NC2000/NC2600C/FC42: RAM $03E9 -> 0..15 (UI 1..16, default 8 -> 9)
//   NC3000:              RAM $03E8 -> 0..15 (UI 1..16, default 8 -> 9)
//   NC1020:              RAM $0532 -> 0..7  (UI 1..8,  default 4 -> 5)
//   PC1000:              hardware potentiometer only (no OS register)
static bool read_wqx_system_brightness(int &level_1based, int &max_level, double &normalized_contrast) {
  if (nc2000mode || tc1000mode) {
    uint8_t raw = nc2k_states.ram[0x03E9];
    if (raw > 15 || (!lcd_last_on_state && raw == 0)) {
      raw = 8;
    }
    level_1based = (int)raw + 1;
    max_level = 16;
    normalized_contrast = (raw <= 8) ? ((double)raw - 8.0) / 8.0 : ((double)raw - 8.0) / 7.0;
    return true;
  }
  if (nc3000mode) {
    uint8_t raw = nc2k_states.ram[0x03E8];
    if (raw > 15 || (!lcd_last_on_state && raw == 0)) {
      raw = 8;
    }
    level_1based = (int)raw + 1;
    max_level = 16;
    normalized_contrast = (raw <= 8) ? ((double)raw - 8.0) / 8.0 : ((double)raw - 8.0) / 7.0;
    return true;
  }
  if (nc1020mode) {
    uint8_t raw = nc2k_states.ram[0x0532];
    if (raw > 7 || (!lcd_last_on_state && raw == 0)) {
      raw = 4;
    }
    level_1based = (int)raw + 1;
    max_level = 8;
    normalized_contrast = (raw <= 4) ? ((double)raw - 4.0) / 4.0 : ((double)raw - 4.0) / 3.0;
    return true;
  }
  level_1based = 0;
  max_level = 0;
  normalized_contrast = 0.0;
  return false;
}

static void compute_lcd_luma_levels(
    double contrast,
    bool has_gap,
    unsigned char out_colors[4],
    unsigned char out_shadows[4],
    double &out_stripe_alpha) {
  const double c = std::clamp(contrast, -1.0, 1.0);
  const double base[4] = {
    has_gap ? 245.0 : 255.0,
    has_gap ? 180.0 : 184.0,
    has_gap ? 105.0 : 106.0,
    0.0
  };

  if (std::abs(c) < 1e-4) {
    for (int k = 0; k < 4; ++k) {
      out_colors[k] = clamp_u8(base[k]);
    }
    out_shadows[0] = 255;
    out_shadows[1] = (unsigned char)(out_colors[1] + (255 - out_colors[1]) / 8);
    out_shadows[2] = (unsigned char)(out_colors[2] + (255 - out_colors[2]) / 4);
    out_shadows[3] = (unsigned char)(out_colors[3] + (255 - out_colors[3]) / 3);
    out_stripe_alpha = 1.0;
    return;
  }

  if (c < 0.0) {
    // Lower VLCD bias: lighter ink & brighter background
    const double t = -c; // (0, 1]
    const double bg = base[0] + (255.0 - base[0]) * 0.65 * t;
    const double ink = 1.0 - 0.78 * t; // keeps text faintly legible even at level 1
    for (int k = 0; k < 4; ++k) {
      const double dk = (base[0] - base[k]) / base[0];
      out_colors[k] = clamp_u8(bg * (1.0 - dk * ink));
    }
    out_shadows[0] = 255;
    out_shadows[1] = (unsigned char)(out_colors[1] + (255 - out_colors[1]) / 8);
    out_shadows[2] = (unsigned char)(out_colors[2] + (255 - out_colors[2]) / 4);
    out_shadows[3] = (unsigned char)(out_colors[3] + (255 - out_colors[3]) / 3);
    out_stripe_alpha = std::clamp(ink, 0.20, 1.0);
  } else {
    // Higher VLCD bias: richer darks + authentic STN over-bias background darkening at high levels
    const double t = c; // (0, 1]
    const double bg_drop = 92.0 * t * t;
    const double bg = std::max(145.0, base[0] - bg_drop);
    const double gamma = 1.0 + 1.15 * t;
    for (int k = 0; k < 4; ++k) {
      const double dk = (base[0] - base[k]) / base[0];
      const double inv = std::max(0.0, 1.0 - dk);
      out_colors[k] = clamp_u8(bg * std::pow(inv, gamma));
    }
    const unsigned char bg_gap = clamp_u8(255.0 - bg_drop * 0.55);
    out_shadows[0] = bg_gap;
    out_shadows[1] = (unsigned char)(out_colors[1] + (bg_gap - out_colors[1]) / 8);
    out_shadows[2] = (unsigned char)(out_colors[2] + (bg_gap - out_colors[2]) / 4);
    out_shadows[3] = (unsigned char)(out_colors[3] + (bg_gap - out_colors[3]) / 3);
    out_stripe_alpha = 1.0;
  }
}

#ifdef __EMSCRIPTEN__
extern "C" {
  EMSCRIPTEN_KEEPALIVE
  void set_lcd_pixel_gap(int enabled) {
    bool next = (enabled != 0);
    if (lcd_pixel_gap_enabled != next) {
      lcd_pixel_gap_enabled = next;
      lcd_snap_next_frame = true;
      lcd_filter_settled = false;
    }
  }

  EMSCRIPTEN_KEEPALIVE
  void set_lcd_rgb_scale(double r, double g, double b) {
    r_scale = std::clamp(r, 0.0, 1.0);
    g_scale = std::clamp(g, 0.0, 1.0);
    b_scale = std::clamp(b, 0.0, 1.0);
    lcd_snap_next_frame = true;
    lcd_filter_settled = false;
  }

  EMSCRIPTEN_KEEPALIVE
  void set_lcd_contrast_config(int follow_system, double manual_offset) {
    lcd_follow_system_brightness = (follow_system != 0);
    lcd_contrast_offset = std::clamp(manual_offset, -1.0, 1.0);
    lcd_snap_next_frame = true;
    lcd_filter_settled = false;
  }

  EMSCRIPTEN_KEEPALIVE
  void set_lcd_latency_effect(int enabled) {
    enable_lcd_latency_effect = (enabled != 0);
    if (!enable_lcd_latency_effect) {
      lcd_snap_next_frame = true;
    }
    lcd_filter_settled = false;
  }

  EMSCRIPTEN_KEEPALIVE
  void set_lcd_latency_tau(int enabled, double tau_ms) {
    enable_lcd_latency_effect = (enabled != 0);
    lcd_latency_tau_ms = std::clamp(tau_ms, 5.0, 220.0);
    if (!enable_lcd_latency_effect) {
      lcd_snap_next_frame = true;
    }
    lcd_filter_settled = false;
  }

  EMSCRIPTEN_KEEPALIVE
  int get_wqx_system_brightness() {
    int level = 0, max_level = 0;
    double norm = 0.0;
    if (!read_wqx_system_brightness(level, max_level, norm)) {
      return 0;
    }
    return level;
  }

  EMSCRIPTEN_KEEPALIVE
  int get_wqx_system_brightness_max() {
    int level = 0, max_level = 0;
    double norm = 0.0;
    if (!read_wqx_system_brightness(level, max_level, norm)) {
      return 0;
    }
    return max_level;
  }
}
#endif

static inline uint32_t pack_rgba8888_le(unsigned char r, unsigned char g, unsigned char b) {
  // Little-endian memory layout for SDL_PIXELFORMAT_RGBA8888: {A=0, B, G, R}
  return ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8);
}

int render_cnt=0;
u64_t last_inner_render_tick=0;
u64_t last_outer_render_tick=0;
void Render(u64_t tick) {
  extern SDL_Renderer* renderer;
  extern MyLCDView*  lcdview;

  // Handle tick reset after ROM reload
  if (tick < last_step_tick) {
    last_step_tick = tick;
    last_inner_render_tick = tick;
    last_outer_render_tick = tick;
    lcd_filter_initialized = false;
    lcd_filter_settled = false;
  }

  const bool do_step = !lcd_filter_initialized || (tick != last_step_tick);
  const bool do_SDL_refresh = (tick / LCD_OUTER_REFRESH_INTERVAL != last_outer_render_tick / LCD_OUTER_REFRESH_INTERVAL);

  if (!do_step && !do_SDL_refresh) {
    return;
  }

  int dt_ms = 1;
  if (lcd_filter_initialized && tick > last_step_tick) {
    dt_ms = (int)std::min<u64_t>(tick - last_step_tick, 16);
  }
  if (do_step) {
    last_step_tick = tick;
    last_inner_render_tick = tick;
  }

  unsigned char &lcden = nc2k_states.lcden;
  unsigned char &lcdon = nc2k_states.lcdon;
  bool lcd_on = true;
  if(tc800mode){
    lcd_on = tc800_is_lcd_on();
  }else if(nc2000mode||nc1020mode||nc3000mode||tc1000mode||pc1000mode){
    uint8_t* ram_io=nc2k_states.ram_io;
    if(nc2000mode) lcd_on = (lcden && lcdon); //pin31 is lcden, nc2000 connects it, nc1020 doesn't connect it
    else lcd_on = lcdon; // SPDC1064 changed $0B b1 from LCDEN to FMEN
    if((nc2000mode||nc1020mode||nc3000mode||tc1000mode) && (ram_io[0x05] & 0x07) == 0){ // SPDC1024/1064: CPS=000 disables LCD shift clock CP
      lcd_on=false;
    }
    if(is_clk_off()){ //clk off
      lcd_on=false;
    }
  }
  lcd_last_on_state = lcd_on;

  const uint8_t* tc800_rgba = nullptr;
  if (console_on){
    draw_console();
  }else if(tc800mode){
    tc800_rgba = lcd_on ? tc800_get_frame_rgba() : nullptr;
  }else if(!lcd_on) {
    memset(lcd_buf, 0, sizeof(lcd_buf));
  }else{
    CopyLcdBuffer(lcd_buf);
  }

  const int effective_gap_size = lcd_pixel_gap_enabled ? gap_size : 0;
  const int effective_pixel_size = total_size - effective_gap_size;
  const bool has_gap = (effective_gap_size > 0);

  double effective_contrast = 0.0;
  if (lcd_on && !console_on) {
    double sys_norm = 0.0;
    if (lcd_follow_system_brightness) {
      int lvl = 0, max_lvl = 0;
      read_wqx_system_brightness(lvl, max_lvl, sys_norm);
    }
    effective_contrast = std::clamp(sys_norm + lcd_contrast_offset, -1.0, 1.0);
  }

  if (std::abs(effective_contrast - lcd_prev_effective_contrast) > 1e-4) {
    lcd_prev_effective_contrast = effective_contrast;
    lcd_filter_settled = false;
  }

  unsigned char colors[4];
  unsigned char shadows[4];
  compute_lcd_luma_levels(effective_contrast, has_gap, colors, shadows, lcd_stripe_alpha_scale);

  const bool is_grey_mode = !tc800mode && (get_lcd_segment_size() == SCREEN_WIDTH * 2);
  const size_t buf_bytes = (!console_on && is_grey_mode)
      ? (SCREEN_WIDTH * SCREEN_HEIGHT / 4)
      : (SCREEN_WIDTH * SCREEN_HEIGHT / 8);

  // Step the 1000Hz 3rd-order physical STN LCD luminance filter
  if (do_step && !console_on) {
    bool same_raw = false;
    if (tc800mode) {
      static uint8_t cur_tc800_gray[LCD_PIXELS];
      if (tc800_rgba) {
        for (int pos = 0; pos < LCD_PIXELS; ++pos) {
          cur_tc800_gray[pos] = tc800_rgba[pos * 4];
        }
      } else {
        memset(cur_tc800_gray, 255, sizeof(cur_tc800_gray));
      }
      same_raw = lcd_filter_initialized && lcd_prev_tc800_mode &&
                 (memcmp(cur_tc800_gray, lcd_prev_tc800_gray, sizeof(cur_tc800_gray)) == 0);
      if (!same_raw) {
        memcpy(lcd_prev_tc800_gray, cur_tc800_gray, sizeof(cur_tc800_gray));
        lcd_prev_tc800_mode = true;
        lcd_filter_settled = false;
      }
    } else {
      same_raw = lcd_filter_initialized && !lcd_prev_tc800_mode &&
          (is_grey_mode == lcd_prev_grey_mode) &&
          (memcmp(lcd_buf, lcd_prev_raw_buf, buf_bytes) == 0);

      if (!same_raw) {
        memcpy(lcd_prev_raw_buf, lcd_buf, buf_bytes);
        lcd_prev_grey_mode = is_grey_mode;
        lcd_prev_tc800_mode = false;
        lcd_filter_settled = false;
      }
    }

    const bool snap = !enable_lcd_latency_effect || lcd_snap_next_frame || !lcd_filter_initialized;
    if (snap || !lcd_filter_settled) {
      const float c0 = (float)colors[0];
      const float c1 = (float)colors[1];
      const float c2 = (float)colors[2];
      const float c3 = (float)colors[3];
      const float lut[4] = { c0, c1, c2, c3 };

      // 3rd-order critically-damped cascade: each stage has time constant tau / 3
      const double stage_tau = std::max(1.0, lcd_latency_tau_ms / 3.0);
      const float alpha = snap ? 1.0f : (float)(1.0 - std::exp(-(double)dt_ms / stage_tau));

      float max_err = 0.0f;
      if (tc800mode) {
        const float span = c3 - c0;
        for (int pos = 0; pos < LCD_PIXELS; ++pos) {
          float darkness = (255.0f - (float)lcd_prev_tc800_gray[pos]) / 255.0f;
          float target = c0 + span * darkness;
          if (snap) {
            lcd_stage1[pos] = target;
            lcd_stage2[pos] = target;
            lcd_stage3[pos] = target;
          } else {
            float s1 = lcd_stage1[pos] + (target - lcd_stage1[pos]) * alpha;
            float s2 = lcd_stage2[pos] + (s1 - lcd_stage2[pos]) * alpha;
            float s3 = lcd_stage3[pos] + (s2 - lcd_stage3[pos]) * alpha;
            lcd_stage1[pos] = s1;
            lcd_stage2[pos] = s2;
            lcd_stage3[pos] = s3;
            float err = std::abs(target - s3);
            if (err > max_err) max_err = err;
          }
        }
      } else if (!is_grey_mode) {
        for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT / 8; ++i) {
          uint8_t byte = lcd_buf[i];
          int base = i * 8;
          for (int j = 0; j < 8; ++j) {
            int pos = base + j;
            float target = (byte & (1 << (7 - j))) ? c3 : c0;
            if (snap) {
              lcd_stage1[pos] = target;
              lcd_stage2[pos] = target;
              lcd_stage3[pos] = target;
            } else {
              float s1 = lcd_stage1[pos] + (target - lcd_stage1[pos]) * alpha;
              float s2 = lcd_stage2[pos] + (s1 - lcd_stage2[pos]) * alpha;
              float s3 = lcd_stage3[pos] + (s2 - lcd_stage3[pos]) * alpha;
              lcd_stage1[pos] = s1;
              lcd_stage2[pos] = s2;
              lcd_stage3[pos] = s3;
              float err = std::abs(target - s3);
              if (err > max_err) max_err = err;
            }
          }
        }
      } else {
        for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT / 8 * 2; ++i) {
          uint8_t byte = lcd_buf[i];
          int base = i * 4;
          for (int j = 0; j < 4; ++j) {
            int pos = base + j;
            uint8_t val = (byte >> (6 - j * 2)) & 0x03;
            float target = lut[val];
            if (snap) {
              lcd_stage1[pos] = target;
              lcd_stage2[pos] = target;
              lcd_stage3[pos] = target;
            } else {
              float s1 = lcd_stage1[pos] + (target - lcd_stage1[pos]) * alpha;
              float s2 = lcd_stage2[pos] + (s1 - lcd_stage2[pos]) * alpha;
              float s3 = lcd_stage3[pos] + (s2 - lcd_stage3[pos]) * alpha;
              lcd_stage1[pos] = s1;
              lcd_stage2[pos] = s2;
              lcd_stage3[pos] = s3;
              float err = std::abs(target - s3);
              if (err > max_err) max_err = err;
            }
          }
        }
      }

      lcd_filter_initialized = true;
      if (snap || (same_raw && max_err < 0.08f)) {
        if (!snap) {
          // Snap tiny residual tail so settled screen is exact
          if (tc800mode) {
            const float span = c3 - c0;
            for (int pos = 0; pos < LCD_PIXELS; ++pos) {
              float darkness = (255.0f - (float)lcd_prev_tc800_gray[pos]) / 255.0f;
              float target = c0 + span * darkness;
              lcd_stage1[pos] = target;
              lcd_stage2[pos] = target;
              lcd_stage3[pos] = target;
            }
          } else if (!is_grey_mode) {
            for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT / 8; ++i) {
              uint8_t byte = lcd_buf[i];
              int base = i * 8;
              for (int j = 0; j < 8; ++j) {
                int pos = base + j;
                float target = (byte & (1 << (7 - j))) ? c3 : c0;
                lcd_stage1[pos] = target;
                lcd_stage2[pos] = target;
                lcd_stage3[pos] = target;
              }
            }
          } else {
            for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT / 8 * 2; ++i) {
              uint8_t byte = lcd_buf[i];
              int base = i * 4;
              for (int j = 0; j < 4; ++j) {
                int pos = base + j;
                float target = lut[(byte >> (6 - j * 2)) & 0x03];
                lcd_stage1[pos] = target;
                lcd_stage2[pos] = target;
                lcd_stage3[pos] = target;
              }
            }
          }
        }
        lcd_filter_settled = true;
      }
    }
  }

  if (!do_SDL_refresh) {
    return;
  }

  last_outer_render_tick = tick;
  render_cnt++;
  lcd_snap_next_frame = false;

  // Update column-0 side icons for lcdview
  if (!console_on) {
    if (tc800mode) {
      const uint8_t* aux = tc800_get_aux_lcd();
      for (int r = 0; r < SCREEN_HEIGHT; ++r) {
        lcdview->setPixel(0, r, (lcd_on && aux && aux[r]) ? 3 : 0);
      }
    } else if (!is_grey_mode) {
      for (int r = 0; r < SCREEN_HEIGHT; ++r) {
        bool pixel = (lcd_buf[r * 20] & 0x80) != 0;
        lcdview->setPixel(0, r, pixel ? 3 : 0);
      }
    } else {
      for (int r = 0; r < SCREEN_HEIGHT; ++r) {
        uint8_t val = (lcd_buf[r * 40] >> 6) & 0x03;
        lcdview->setPixel(0, r, val);
      }
    }
  }

  static SDL_Rect source = { 0, 0, SCREEN_WIDTH*total_size, SCREEN_HEIGHT*total_size };
  unsigned char* bytes = nullptr;
  int pitch = 0;

  SDL_RenderSetLogicalSize(renderer, lcdview->getLCDWidth(), lcdview->getLCDHeight());
  lcdview->paint(renderer, true, lcd_on && !console_on);

  SDL_RenderSetLogicalSize(renderer, (SCREEN_WIDTH +LEFT_GAP +RIGHT_GAP-1) * lcd_scale *total_size+ (LEFT_GAP_EXTRA+RIGHT_GAP_EXTRA)*lcd_scale, SCREEN_HEIGHT * lcd_scale *total_size);
  SDL_LockTexture(lcd_texture, &source, reinterpret_cast<void**>(&bytes), &pitch);

  uint32_t (*out_px)[SCREEN_WIDTH * total_size] = reinterpret_cast<decltype(out_px)>(lcd_effect_buffer);

  if (console_on) {
    const uint32_t c_white = pack_rgba8888_le(clamp_u8(colors[0]*r_scale), clamp_u8(colors[0]*g_scale), clamp_u8(colors[0]*b_scale));
    const uint32_t c_white_sh = pack_rgba8888_le(clamp_u8(shadows[0]*r_scale), clamp_u8(shadows[0]*g_scale), clamp_u8(shadows[0]*b_scale));
    const uint32_t c_con_fg = pack_rgba8888_le(0, 0, 255);
    const uint32_t c_con_sh = pack_rgba8888_le(0, 255, 0);
    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT / 8; ++i) {
      uint8_t byte = lcd_buf[i];
      for (int j = 0; j < 8; ++j) {
        bool pixel = (byte & (1 << (7 - j))) != 0;
        int pos = i * 8 + j;
        int r = pos / 160;
        int c = pos % 160;
        int u = r * total_size;
        int v = c * total_size;
        uint32_t v1 = pixel ? c_con_fg : c_white;
        uint32_t v2 = pixel ? c_con_sh : c_white_sh;
        for (int ii = 0; ii < effective_pixel_size; ++ii) {
          uint32_t *p2 = &out_px[u + ii][v];
          for (int jj = 0; jj < effective_pixel_size; ++jj) {
            *(p2++) = v1;
          }
        }
        for (int ii = 0; ii < effective_gap_size; ++ii) {
          for (int jj = 0; jj < total_size; ++jj) {
            out_px[u + jj][v + effective_pixel_size + ii] = v2;
            out_px[u + effective_pixel_size + ii][v + jj] = v2;
          }
        }
      }
    }
  } else {
    for (int r = 0; r < SCREEN_HEIGHT; ++r) {
      const int u = r * total_size;
      const int row_base = r * SCREEN_WIDTH;
      for (int c = 0; c < SCREEN_WIDTH; ++c) {
        const int v = c * total_size;
        const float luma = lcd_stage3[row_base + c];
        const uint32_t v1 = pack_rgba8888_le(
            clamp_u8(luma * r_scale),
            clamp_u8(luma * g_scale),
            clamp_u8(luma * b_scale));

        for (int ii = 0; ii < effective_pixel_size; ++ii) {
          uint32_t *p2 = &out_px[u + ii][v];
          for (int jj = 0; jj < effective_pixel_size; ++jj) {
            *(p2++) = v1;
          }
        }

        if (effective_gap_size > 0) {
          const float sh_luma = map_luma_to_shadow(luma, colors, shadows);
          const uint32_t v2 = pack_rgba8888_le(
              clamp_u8(sh_luma * r_scale),
              clamp_u8(sh_luma * g_scale),
              clamp_u8(sh_luma * b_scale));
          for (int ii = 0; ii < effective_gap_size; ++ii) {
            for (int jj = 0; jj < total_size; ++jj) {
              out_px[u + jj][v + effective_pixel_size + ii] = v2;
              out_px[u + effective_pixel_size + ii][v + jj] = v2;
            }
          }
        }
      }
    }
  }

  memcpy(bytes, lcd_effect_buffer, SCREEN_HEIGHT * total_size * SCREEN_WIDTH * total_size * 4);
  SDL_UnlockTexture(lcd_texture);

  static SDL_Rect destination =
    { LEFT_GAP* lcd_scale *total_size + LEFT_GAP_EXTRA*lcd_scale, 0, SCREEN_WIDTH* lcd_scale *total_size, SCREEN_HEIGHT * lcd_scale *total_size };

  static SDL_Rect source2 = { 1*total_size, 0, (SCREEN_WIDTH-1)*total_size, SCREEN_HEIGHT*total_size };
  static SDL_Rect destination2 =
    { LEFT_GAP* lcd_scale *total_size + LEFT_GAP_EXTRA*lcd_scale, 0, (SCREEN_WIDTH -1)* lcd_scale *total_size, SCREEN_HEIGHT * lcd_scale *total_size };
  if(console_on) SDL_RenderCopy(renderer, lcd_texture, &source, &destination);
  else SDL_RenderCopy(renderer, lcd_texture, &source2, &destination2);

  SDL_RenderPresent(renderer);
}
