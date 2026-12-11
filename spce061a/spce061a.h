#pragma once

#include <cstddef>
#include <cstdint>

// SPCE061A speech co-processor integration for NC3000 / TC1000S.
// Extracts /sysdir/升级061.bin from NOR+NAND GFFS and bridges UART + control pins + DAC audio.

void spce061a_init();
void spce061a_shutdown();
void spce061a_reset();

bool spce061a_is_attached();

// Advance SPCE061A co-processor to current 6502 cycle count and flush audio samples.
void spce061a_step(uint64_t host_cycles);

// Notify SPCE061A after 6502 writes to $0E, $16, or $17 (reset/wake control pins).
void spce061a_update_pins();

// UART bridge for $3A..$3D when NC3000/TC1000 selects internal speech co-processor.
bool spce061a_uart_is_active();
bool spce061a_uart_can_read();
uint8_t spce061a_uart_read();
void spce061a_uart_write(uint8_t byte);
void spce061a_uart_clear_rx();
