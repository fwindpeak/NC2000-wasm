#pragma once
#include "comm.h"

extern uint8_t lcd_buf[SCREEN_WIDTH * SCREEN_HEIGHT / 8*2];
extern unsigned char *lcd_effect_buffer;
extern SDL_Texture *lcd_texture;

void Render(u64_t);
void init_lcd_stripe();

// Runtime display configuration (controllable from JS/WASM bridge)
extern bool lcd_pixel_gap_enabled;
extern bool lcd_follow_system_brightness;
extern double lcd_contrast_offset;
double lcd_get_stripe_alpha_scale();
