#pragma once

#include <cstdint>
#include <string>

void tc800_load_rom();
void tc800_run_slice(uint32_t time_slice_ms);
void tc800_cold_reset();
void tc800_warm_reset();
void tc800_sync_time();
void tc800_save_flash(const std::string& file_prefix);
void tc800_save_state(const std::string& file_prefix);
void tc800_load_state();
void tc800_set_key_matrix(int row, int col, bool down);
void tc800_clear_keys();

bool tc800_is_lcd_on();
const uint8_t* tc800_get_frame_rgba();
const uint8_t* tc800_get_aux_lcd();
