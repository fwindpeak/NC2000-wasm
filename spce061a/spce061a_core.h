#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct spce061a_core spce061a_core_t;

typedef struct spce061a_callbacks {
  void (*on_dac_sample)(void* userdata, uint16_t raw_dac, int enabled, uint32_t cyc);
  void (*on_dac_enable)(void* userdata, int enabled, uint32_t cyc);
  void (*on_uart_tx)(void* userdata, uint8_t byte, uint32_t cyc);
} spce061a_callbacks_t;

spce061a_core_t* spce061a_core_create(const spce061a_callbacks_t* cb, void* userdata);
void spce061a_core_destroy(spce061a_core_t* core);

int spce061a_core_attach(spce061a_core_t* core, const uint8_t* rom_bytes, size_t rom_len,
                         uint32_t now_cyc, uint8_t pins, int force);

void spce061a_core_step(spce061a_core_t* core, uint32_t target_cyc);
void spce061a_core_uart_rx(spce061a_core_t* core, uint8_t byte, uint32_t now_cyc);
void spce061a_core_set_pins(spce061a_core_t* core, uint8_t pins, uint32_t now_cyc);

#ifdef __cplusplus
}
#endif
