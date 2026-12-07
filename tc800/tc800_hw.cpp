#include "tc800_core.h"

#include <algorithm>
#include <cstring>
#include <ctime>

namespace tc800 {

static constexpr uint16_t kGpioMasks[4] = {0xF00Fu, 0x0E00u, 0xFFFFu, 0xFFFFu};
static constexpr uint64_t kAudioTimerARates[5] = {25804800ULL, 201600ULL, 32768ULL, 8192ULL, 4096ULL};

static inline uint64_t sat_add_u64(uint64_t a, uint64_t b) {
  uint64_t r = a + b;
  return (r < a) ? UINT64_MAX : r;
}

static inline uint64_t sat_mul_u64(uint64_t a, uint64_t b) {
  if (a == 0 || b == 0) return 0;
  if (a > UINT64_MAX / b) return UINT64_MAX;
  return a * b;
}

static inline uint64_t sat_sub_u64(uint64_t a, uint64_t b) {
  return (a > b) ? (a - b) : 0ULL;
}

static DateTimeFields default_host_datetime() {
  DateTimeFields dt{};
  std::time_t now = std::time(nullptr);
  std::tm local_tm{};
#if defined(_WIN32)
  localtime_s(&local_tm, &now);
#else
  localtime_r(&now, &local_tm);
#endif
  int y = local_tm.tm_year;
  if (y < 0) y = 0;
  if (y > 150) y = 150;
  dt.year_since_1900 = static_cast<uint16_t>(y);
  dt.month_0based = static_cast<uint16_t>(local_tm.tm_mon);
  dt.day_1based = static_cast<uint16_t>(local_tm.tm_mday);
  dt.hour = static_cast<uint16_t>(local_tm.tm_hour % 24);
  dt.minute = static_cast<uint16_t>(local_tm.tm_min % 60);
  dt.second = static_cast<uint16_t>(local_tm.tm_sec % 60);
  return dt;
}

// ---------------- Audio ----------------

void AudioState::reset() {
  pcm_queue.clear();
  for (int c = 0; c < 2; ++c) {
    for (int i = 0; i < 8; ++i) fifo[c][i] = 0x8000u;
    fifo_read_idx[c] = 0;
    fifo_write_idx[c] = 0;
    fifo_count[c] = 0;
    ch_ctrl[c] = 0;
    ch_fifo_ctrl[c] = 0;
    ch_dac[c] = 0x8000u;
  }
  timer_a_acc = 0;
  timer_b_acc = 0;
  sample_acc = 0;
  timer_a_ctrl = 0;
  timer_a_preload = 0;
  timer_b_ctrl = 0;
  timer_b_preload = 0;
  global_ctrl = 0x4000u;
  beeper_level = 0;
}

uint16_t AudioState::read(uint16_t io_offset) const {
  switch (io_offset) {
    case 200: return timer_a_ctrl;
    case 202: return timer_a_preload;
    case 208: return timer_b_ctrl;
    case 210: return timer_b_preload;
    case 224: return global_ctrl;
    case 240: return ch_ctrl[0];
    case 241: return ch_dac[0];
    case 242: {
      uint32_t cnt = fifo_count[0];
      return static_cast<uint16_t>((ch_fifo_ctrl[0] & 0x7FF0u) | cnt | (cnt == 8u ? 0x8000u : 0u));
    }
    case 248: return ch_ctrl[1];
    case 249: return ch_dac[1];
    case 250: {
      uint32_t cnt = fifo_count[1];
      return static_cast<uint16_t>((ch_fifo_ctrl[1] & 0x7FF0u) | cnt | (cnt == 8u ? 0x8000u : 0u));
    }
    default: return 0xFFFFu;
  }
}

void AudioState::write(uint16_t io_offset, uint16_t val) {
  switch (io_offset) {
    case 200: {
      uint16_t old = timer_a_ctrl;
      uint16_t keep_irq = (static_cast<int16_t>(val) < 0) ? 0u : (old & 0x8000u);
      timer_a_ctrl = static_cast<uint16_t>(keep_irq | (val & 0x7FFFu));
      if (((old ^ val) & 0x200Fu) != 0) {
        timer_a_acc = 0;
      }
      break;
    }
    case 202:
      timer_a_acc = 0;
      timer_a_preload = val;
      break;
    case 208:
      timer_b_acc = 0;
      timer_b_ctrl = static_cast<uint16_t>(val & 0x7FFFu);
      break;
    case 210:
      timer_b_acc = 0;
      timer_b_preload = val;
      break;
    case 224:
      global_ctrl = val;
      if (val & 0x0800u) {
        for (int c = 0; c < 2; ++c) {
          fifo_read_idx[c] = 0;
          fifo_write_idx[c] = 0;
          fifo_count[c] = 0;
        }
        global_ctrl = static_cast<uint16_t>(val & 0xF7FFu);
      }
      break;
    case 240:
    case 248: {
      int ch = (io_offset == 248) ? 1 : 0;
      ch_ctrl[ch] = static_cast<uint16_t>(val & 0x7FFFu);
      break;
    }
    case 241:
    case 249: {
      int ch = (io_offset == 249) ? 1 : 0;
      // Check high byte of ch_ctrl[ch] & 3 (bits 8..9 = FIFO mode)
      if (((ch_ctrl[ch] >> 8) & 3u) == 0) {
        ch_dac[ch] = val;
      } else {
        if (fifo_count[ch] < 8u) {
          fifo[ch][fifo_write_idx[ch] & 7u] = val;
          fifo_count[ch] += 1;
          fifo_write_idx[ch] = (fifo_write_idx[ch] + 1u) & 7u;
        }
      }
      break;
    }
    case 242:
    case 250: {
      int ch = (io_offset == 250) ? 1 : 0;
      ch_fifo_ctrl[ch] = static_cast<uint16_t>(val & 0x00F0u);
      if (val & 0x0100u) {
        fifo_read_idx[ch] = 0;
        fifo_write_idx[ch] = 0;
        fifo_count[ch] = 0;
      }
      break;
    }
    default:
      break;
  }
}

void AudioState::advance(uint64_t cycles) {
  // Audio Timer A
  if (timer_a_ctrl & 0x2000u) {
    uint32_t sel = timer_a_ctrl & 0x0Fu;
    if (sel <= 4u) {
      timer_a_acc = sat_add_u64(timer_a_acc, kAudioTimerARates[sel] * cycles);
      uint64_t threshold = (65536ULL - static_cast<uint64_t>(timer_a_preload)) * CPU_CLOCK_HZ;
      if (timer_a_acc >= threshold) {
        timer_a_ctrl |= 0x8000u;
        timer_a_acc %= threshold;
      }
    }
  }

  // Interleaved Timer B + 48kHz DAC sampler
  uint64_t rem = cycles;
  while (rem > 0) {
    uint64_t to_sample = sat_sub_u64(CPU_CLOCK_HZ, sample_acc);
    uint64_t cyc_for_sample = (to_sample + 47999ULL) / 48000ULL;

    bool tb_en = (timer_b_ctrl & 0x2000u) != 0;
    uint64_t tb_rate = (timer_b_ctrl & 8u) ? 96000ULL : 25804800ULL;
    uint64_t tb_threshold = (65536ULL - static_cast<uint64_t>(timer_b_preload)) * CPU_CLOCK_HZ;
    uint64_t cyc_for_tb = UINT64_MAX;
    if (tb_en) {
      uint64_t to_tb = sat_sub_u64(tb_threshold, timer_b_acc);
      cyc_for_tb = (to_tb + tb_rate - 1ULL) / tb_rate;
    }

    uint64_t step = std::min(rem, std::min(cyc_for_sample, cyc_for_tb));
    if (step == 0) step = 1;

    sample_acc = sat_add_u64(sample_acc, step * 48000ULL);

    if (tb_en) {
      timer_b_acc = sat_add_u64(timer_b_acc, sat_mul_u64(step, tb_rate));
      while (timer_b_acc >= tb_threshold) {
        timer_b_acc -= tb_threshold;
        for (int ch = 0; ch < 2; ++ch) {
          // Bits 8..10 + 13 = 0x2300 (8960): channel enabled + FIFO mode
          if ((ch_ctrl[ch] & 0x2300u) == 0x2300u) {
            uint32_t level_thresh = (ch_fifo_ctrl[ch] >> 4) & 0x0Fu;
            if (fifo_count[ch] > 0) {
              uint16_t s = fifo[ch][fifo_read_idx[ch] & 7u];
              fifo_count[ch] -= 1;
              fifo_read_idx[ch] = (fifo_read_idx[ch] + 1u) & 7u;
              ch_dac[ch] = s;
              if (fifo_count[ch] <= level_thresh && (ch_ctrl[ch] & 0x4000u)) {
                ch_ctrl[ch] |= 0x8000u;
              }
            } else {
              if (ch_ctrl[ch] & 0x4000u) {
                ch_ctrl[ch] |= 0x8000u;
              }
            }
          }
        }
      }
    }

    rem -= step;

    while (sample_acc >= CPU_CLOCK_HZ) {
      sample_acc -= CPU_CLOCK_HZ;
      int32_t s0 = static_cast<int16_t>((ch_dac[0] & 0xFFC0u) ^ 0x8000u);
      int32_t s1 = static_cast<int16_t>((ch_dac[1] & 0xFFC0u) ^ 0x8000u);
      int32_t mixed = ((s0 + s1) >> 1) + (beeper_level ? 8191 : 0);
      if (mixed > 32767) mixed = 32767;
      if (mixed < -32768) mixed = -32768;
      int16_t out_s = static_cast<int16_t>(mixed);

      if ((pcm_queue.size() & ~size_t(1)) == AUDIO_QUEUE_MAX_SAMPLES) {
        pcm_queue.pop_front();
        pcm_queue.pop_front();
      }
      pcm_queue.push_back(out_s);
      pcm_queue.push_back(out_s);
    }
  }
}

// ---------------- UART ----------------

void UartState::reset() {
  rx_fifo.clear();
  rx_pending.clear();
  tx_fifo.clear();
  rx_period = 0;
  rx_timer = 0;
  tx_timer = 0;
  std::memset(regs, 0, sizeof(regs));
  regs[4] = 0x0010u; // RX empty flag
  tx_busy = 0;
  tx_byte = 0;
}

void UartState::refresh_status() {
  regs[4] &= static_cast<uint16_t>(~0x0030u);
  if (rx_fifo.empty()) regs[4] |= 0x0010u;
  if (tx_busy == 1) regs[4] |= 0x0020u;
}

uint16_t UartState::read(uint16_t reg_idx) {
  if (reg_idx == 0) {
    uint8_t b = 0;
    if (!rx_fifo.empty()) {
      b = rx_fifo.front();
      rx_fifo.pop_front();
    }
    refresh_status();
    return b;
  }
  if (reg_idx == 4) {
    refresh_status();
  }
  return (reg_idx < 10) ? regs[reg_idx] : 0;
}

void UartState::write(uint16_t reg_idx, uint16_t val) {
  if (reg_idx == 0) {
    if (!tx_busy) {
      tx_busy = 1;
      tx_byte = static_cast<uint8_t>(val & 0xFFu);
      tx_timer = 4480ULL;
      refresh_status();
    }
    return;
  }
  if (reg_idx < 10) {
    regs[reg_idx] = val;
    if (reg_idx == 4) {
      refresh_status();
    }
  }
}

void UartState::advance(uint64_t cycles) {
  if (!rx_pending.empty()) {
    uint64_t rem = cycles;
    while (!rx_pending.empty()) {
      if (rem < rx_timer) {
        rx_timer -= rem;
        break;
      }
      rem -= rx_timer;
      rx_timer = rx_period;
      if (rx_fifo.size() < 64u) {
        uint8_t b = rx_pending.front();
        rx_pending.pop_front();
        rx_fifo.push_back(b);
        refresh_status();
      }
    }
    if (rx_pending.empty()) {
      rx_timer = 0;
      rx_period = 0;
    }
  } else {
    rx_timer = 0;
    rx_period = 0;
  }

  if (tx_busy == 1) {
    if (tx_timer > cycles) {
      tx_timer -= cycles;
    } else {
      tx_timer = 0;
      if (tx_fifo.size() < 64u) {
        tx_fifo.push_back(tx_byte);
        tx_busy = 0;
        refresh_status();
      } else {
        refresh_status();
      }
    }
  }
}

// ---------------- RTC ----------------

void RtcState::reset() {
  sec_acc = 0;
  timer_acc = 0;
  sec = 0;
  min = 0;
  hour = 0;
  alarm_sec = 0;
  alarm_min = 0;
  alarm_hour = 0;
  ctrl = 0x8000u;
  status = 0;
  enable = 0;
  half_sec = 0;
}

uint16_t RtcState::read(uint16_t io_offset) const {
  switch (io_offset) {
    case 288: return sec;
    case 289: return min;
    case 290: return hour;
    case 292: return alarm_sec;
    case 293: return alarm_min;
    case 294: return alarm_hour;
    case 308: return ctrl;
    case 309: return status;
    case 310: return enable;
    default:  return 0;
  }
}

void RtcState::write(uint16_t io_offset, uint16_t val) {
  switch (io_offset) {
    case 288: sec = val & 63u; break;
    case 289: min = val & 63u; break;
    case 290: hour = val & 31u; break;
    case 292: alarm_sec = val & 63u; break;
    case 293: alarm_min = val & 63u; break;
    case 294: alarm_hour = val & 31u; break;
    case 308: {
      uint16_t old = ctrl;
      ctrl = val & 0x8707u; // 34567
      if ((val & 0x8200u) == 0x8200u && (old & 0x8200u) != 0x8200u) {
        sec_acc = 0;
      }
      if ((val & 0x8100u) == 0x8100u &&
          ((old & 0x8100u) != 0x8100u || ((old ^ val) & 7u) != 0)) {
        timer_acc = 0;
      }
      break;
    }
    case 309:
      status &= static_cast<uint16_t>((~val) | 0xFAF0u); // 64240
      break;
    case 310:
      enable = val & 0x050Fu; // 1295
      break;
    default:
      break;
  }
}

void RtcState::advance(uint64_t cycles) {
  if ((ctrl & 0x8200u) == 0x8200u) {
    sec_acc = sat_add_u64(sec_acc, cycles << 1);
    while (sec_acc >= CPU_CLOCK_HZ) {
      sec_acc -= CPU_CLOCK_HZ;
      half_sec ^= 1u;
      if (half_sec & 1u) {
        status |= 1u;
      } else {
        sec += 1u;
        if (sec < 60u) {
          status |= 3u;
        } else {
          sec = 0;
          min += 1u;
          if (min < 60u) {
            status |= 7u;
          } else {
            min = 0;
            hour = static_cast<uint16_t>((hour + 1u) % 24u);
            status |= 15u;
          }
        }
        if ((ctrl & 0x0400u) && hour == alarm_hour && min == alarm_min && sec == alarm_sec) {
          status |= 0x0400u;
        }
      }
    }
  }

  if ((ctrl & 0x8100u) == 0x8100u) {
    uint32_t shift = (ctrl & 7u) + 4u;
    timer_acc = sat_add_u64(timer_acc, cycles << shift);
    if (timer_acc >= CPU_CLOCK_HZ) {
      status |= 0x0100u;
      timer_acc %= CPU_CLOCK_HZ;
    }
  }
}

// ---------------- NAND ----------------

void NandState::reset_controller() {
  ctrl = 0;
  cmd_reg = 0;
  addr_reg = 0;
  write_reg = 0;
  read_trig = 0;
  std::memset(page_buf, 0xFF, sizeof(page_buf));
  page_addr = 0;
  col_addr = 0;
  read_latch = 0xFFFFu;
  dirty_page = 0;
  op_error = 0;
  state = 0;
  addr_phase = 0;
  status_byte = 0x40u;
}

void NandState::address_byte(uint8_t byte) {
  // states: 0=idle, 1=read_addr, 2=read_ready, 3=prog_addr, 4=prog_data, 5=erase_addr, 6=erase_ready, 7=status
  switch (state) {
    case 1:
    case 3: {
      if (addr_phase == 0) {
        col_addr = static_cast<uint16_t>((col_addr & 0xFF00u) | byte);
        addr_phase = 1;
      } else if (addr_phase == 1) {
        page_addr = byte;
        addr_phase = 2;
      } else if (addr_phase == 2) {
        page_addr |= static_cast<uint32_t>(byte) << 8;
        addr_phase = 3;
        state = (state == 3) ? 4 : 2;
      } else {
        if (state == 3) op_error = 1;
      }
      break;
    }
    case 5: {
      if (addr_phase == 0) {
        page_addr = byte;
        addr_phase = 1;
      } else if (addr_phase == 1) {
        page_addr |= static_cast<uint32_t>(byte) << 8;
        addr_phase = 2;
        state = 6;
      } else {
        op_error = 1;
      }
      break;
    }
    case 4:
    case 6:
      op_error = 1;
      break;
    default:
      break;
  }
}

uint8_t NandState::read_byte(const std::vector<uint8_t>& nand_data) {
  uint8_t out = 0xFFu;
  if (col_addr == 528u) {
    page_addr += 1u;
    col_addr = 0;
  }
  if (col_addr <= 527u) {
    size_t idx = static_cast<size_t>(page_addr) * 528u + col_addr;
    if (idx < nand_data.size()) {
      out = nand_data[idx];
    }
  }
  if (col_addr < 0xFFFFu) {
    col_addr += 1u;
  }
  return out;
}

// ---------------- Hardware ----------------

void HardwareState::init_buffers() {
  int_ram.assign(INT_RAM_WORDS, 0);
  ext_ram.assign(EXT_RAM_WORDS, 0);
  io_regs.assign(IO_REG_WORDS, 0xFFFFu);
  io_regs[0x0A0] = 0;
  io_regs[0x1F0] = 0;
  lcd_rgba.assign(LCD_RGBA_SIZE, 0xFFu);
  std::memset(aux_lcd, 0, sizeof(aux_lcd));

  audio.reset();
  uart.reset();
  rtc.reset();
  nand_ctrl.reset_controller();

  page12_flash_state = 0;
  page12_dirty = 0;
  page12_write_count = 0;
  std::memset(key_matrix, 0, sizeof(key_matrix));
  std::memset(gpio_buf, 0, sizeof(gpio_buf));
  std::memset(gpio_dir, 0, sizeof(gpio_dir));
  std::memset(gpio_attrib, 0, sizeof(gpio_attrib));
  std::memset(gpio_latch, 0, sizeof(gpio_latch));
  std::memset(gpio_wake_armed, 0, sizeof(gpio_wake_armed));

  timebase_acc = 0;
  timebase_ctrl = 0;
  bswap_input = 0;
  key_irq_pending = 0;
  initial_boot = 1;
  battery_settings_ready = 0;
  powered_off = 0;
  sync_datetime_pending = 1;
  reset_requested = 0;
  halt_requested = 0;
  staged_battery_valid = 0;
  std::memset(staged_battery_words, 0, sizeof(staged_battery_words));
}

void HardwareState::reset_peripherals_for_reboot() {
  std::fill(io_regs.begin(), io_regs.end(), 0xFFFFu);
  io_regs[0x0A0] = 0;
  io_regs[0x1F0] = 0;
  std::memset(gpio_buf, 0, sizeof(gpio_buf));
  std::memset(gpio_dir, 0, sizeof(gpio_dir));
  std::memset(gpio_attrib, 0, sizeof(gpio_attrib));
  std::memset(gpio_latch, 0, sizeof(gpio_latch));
  std::memset(gpio_wake_armed, 0, sizeof(gpio_wake_armed));
  timebase_acc = 0;
  timebase_ctrl = 0;
  bswap_input = 0;
  key_irq_pending = 0;

  audio.reset();
  uart.reset();
  nand_ctrl.reset_controller();
  halt_requested = 0;
  page12_flash_state = 0;
  powered_off = 0;
  io_regs[6] &= static_cast<uint16_t>(~1u);

  if (staged_battery_valid & 1u) {
    staged_battery_valid = 0;
    for (size_t i = 0; i < BATTERY_SETTINGS_WORDS; ++i) {
      int_ram[3068 + i] = staged_battery_words[i];
    }
  } else {
    staged_battery_valid = 0;
  }
}

uint8_t HardwareState::compute_keypad_scan_cols() const {
  uint16_t d = gpio_dir[2];
  uint16_t b = gpio_buf[2];
  uint16_t a = gpio_attrib[2];
  uint32_t active_rows = ((~(b ^ a) & d) | (b & ~(a | d))) & 0xFFu;
  uint8_t cols = 0;
  for (uint32_t r = 0; r < 8u; ++r) {
    if ((active_rows >> r) & 1u) {
      cols |= key_matrix[r];
    }
  }
  return cols;
}

uint16_t HardwareState::read_gpio_input(uint32_t port) const {
  uint8_t cols = compute_keypad_scan_cols();
  uint32_t ext_bits = 0;
  uint32_t input_mask = 0xFFFFu;
  if (port == 0) {
    ext_bits = (((static_cast<uint32_t>(cols) << 8) | (cols & 0x0Fu)) & 0x100Fu) |
               ((static_cast<uint32_t>(cols) << 9) & 0xC000u);
    input_mask = 0x2FF0u;
  } else if (port == 1) {
    ext_bits = (static_cast<uint32_t>(cols) << 2) & 0x0200u;
    input_mask = 0xFDFFu;
  }
  uint32_t a = gpio_attrib[port];
  uint32_t b = gpio_buf[port];
  uint32_t d = gpio_dir[port];
  uint32_t in_val = (input_mask & (~a) & b) | ext_bits;
  uint32_t pins = ((~((a ^ b) ^ in_val) & d) ^ in_val) & kGpioMasks[port];
  return static_cast<uint16_t>(pins);
}

void HardwareState::update_beeper_from_port_b() {
  uint32_t bit = ((gpio_dir[1] & ~(gpio_buf[1] ^ gpio_attrib[1])) >> 11) & 1u;
  audio.beeper_level = static_cast<uint8_t>(bit);
}

void HardwareState::sync_datetime_now() {
  DateTimeFields dt = datetime_provider ? datetime_provider() : default_host_datetime();
  rtc.hour = dt.hour % 24u;
  rtc.min = dt.minute % 60u;
  rtc.sec = dt.second % 60u;
  rtc.half_sec = 0;
  rtc.sec_acc = 0;
  int_ram[3062] = dt.year_since_1900;
  int_ram[3063] = dt.month_0based;
  int_ram[3064] = dt.day_1based;
  sync_datetime_pending = 0;
}

uint16_t HardwareState::read_word(uint32_t addr) {
  uint32_t a = addr & 0x3FFFFFu;
  if (a < INT_RAM_WORDS) {
    return int_ram[a];
  }
  if ((a & 0x3FF000u) == 0x007000u) {
    uint16_t io = static_cast<uint16_t>(a - 0x7000u);
    if (io == 0x00A0u) {
      uint16_t base = io_regs[0x0A0] & static_cast<uint16_t>(~0x0030u);
      uint16_t ch0 = (audio.ch_ctrl[0] >> 11) & 0x0010u;
      uint16_t ch1 = (audio.ch_ctrl[1] >> 10) & 0x0020u;
      return static_cast<uint16_t>(base | ch0 | ch1);
    }
    if (io == 0x00A1u) {
      uint16_t rtc_en = rtc.enable & rtc.status;
      uint16_t b0 = ((rtc_en & 0x000Fu) != 0) ? 1u : 0u;
      uint16_t b1 = static_cast<uint16_t>((rtc_en >> 9) & 2u);
      uint16_t b2 = static_cast<uint16_t>((rtc_en >> 6) & 4u);
      uint16_t b10 = (timebase_ctrl >= 0xC000u) ? 0x0400u : 0u;
      uint16_t b13 = static_cast<uint16_t>((audio.timer_a_ctrl >> 2) & 0x2000u);
      return static_cast<uint16_t>(b0 | b1 | b2 | b10 | b13);
    }
    if (io == 0x00B2u) {
      return timebase_ctrl;
    }
    if (io == 0x01F0u) {
      return io_regs[0x1F0];
    }
    if (io >= 0x0060u && io < 0x007Cu) {
      uint32_t port = (io - 0x0060u) >> 3;
      uint32_t reg = io & 7u;
      if (reg == 0) {
        return read_gpio_input(port);
      }
      if (reg == 1) return static_cast<uint16_t>(gpio_buf[port] & kGpioMasks[port]);
      if (reg == 2) return static_cast<uint16_t>(gpio_dir[port] & kGpioMasks[port]);
      if (reg == 3) return static_cast<uint16_t>(gpio_attrib[port] & kGpioMasks[port]);
      if (reg == 4 && io < 0x0070u) {
        uint16_t v = read_gpio_input(port);
        gpio_latch[port] = v;
        gpio_wake_armed[port] = 1;
        return v;
      }
      return 0;
    }
    if (io >= 0x0050u && io < 0x0056u) {
      uint32_t sub = io - 0x0050u;
      if (sub == 0) {
        return static_cast<uint16_t>((nand_ctrl.ctrl ? 0x8000u : 0u) | nand_ctrl.ctrl);
      }
      if (sub == 5) {
        if (nand_ctrl.state == 7) return nand_ctrl.status_byte;
        return nand_ctrl.read_latch;
      }
      if (sub == 1) return nand_ctrl.cmd_reg;
      if (sub == 2) return nand_ctrl.addr_reg;
      if (sub == 3) return nand_ctrl.write_reg;
      if (sub == 4) return nand_ctrl.read_trig;
      return 0xFFFFu;
    }
    if (io >= 0x0100u && io < 0x010Au) {
      return uart.read(static_cast<uint16_t>(io - 0x0100u));
    }
    if ((io >= 0x0120u && io < 0x0127u) || (io >= 0x0134u && io < 0x0138u)) {
      return rtc.read(io);
    }
    if (io == 200 || io == 202 || io == 208 || io == 210 || io == 224 ||
        (io >= 240 && io <= 242) || (io >= 248 && io <= 250)) {
      return audio.read(io);
    }
    return io_regs[io];
  }
  if (a >= 0x008000u && a < 0x120000u) {
    return (a < nor.size()) ? nor[a] : 0xFFFFu;
  }
  if ((a & 0x3F0000u) == 0x120000u) {
    page12_flash_state = 0;
    uint32_t off = a - 0x120000u;
    return (off < page12.size()) ? page12[off] : 0xFFFFu;
  }
  if (a >= 0x130000u && a < 0x150000u) {
    return ext_ram[a - 0x130000u];
  }
  return 0xFFFFu;
}

void HardwareState::nand_read_dma() {
  uint16_t ram_lo = io_regs[896];
  uint16_t ram_hi = io_regs[897];
  uint16_t len_m1 = io_regs[898];
  uint32_t count = static_cast<uint32_t>(len_m1) + 1u;

  if ((ram_hi == 19u || ram_hi == 20u) && (static_cast<uint32_t>(ram_lo) + count <= 65536u)) {
    uint32_t ext_idx = ((static_cast<uint32_t>(ram_hi) << 16) | ram_lo) - 0x130000u;
    if (nand_ctrl.state == 2 && nand_ctrl.addr_phase == 3) {
      for (uint32_t i = 0; i < count; ++i) {
        ext_ram[ext_idx + i] = nand_ctrl.read_byte(nand);
      }
    } else {
      for (uint32_t i = 0; i < count; ++i) {
        ext_ram[ext_idx + i] = 0x00FFu;
      }
    }
  }
  io_regs[902] |= 0x8000u;
}

void HardwareState::nand_write_dma() {
  uint16_t ram_lo = io_regs[896];
  uint16_t ram_hi = io_regs[897];
  uint16_t len_m1 = io_regs[898];
  uint32_t count = static_cast<uint32_t>(len_m1) + 1u;

  std::vector<uint8_t> tmp;
  bool valid_src = false;
  if (ram_hi == 0u && static_cast<uint32_t>(ram_lo) + count <= INT_RAM_WORDS) {
    tmp.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
      tmp[i] = static_cast<uint8_t>(int_ram[ram_lo + i] & 0xFFu);
    }
    valid_src = true;
  } else if ((ram_hi == 19u || ram_hi == 20u) && static_cast<uint32_t>(ram_lo) + count <= 65536u) {
    uint32_t ext_idx = ((static_cast<uint32_t>(ram_hi) << 16) | ram_lo) - 0x130000u;
    tmp.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
      tmp[i] = static_cast<uint8_t>(ext_ram[ext_idx + i] & 0xFFu);
    }
    valid_src = true;
  }

  if (!valid_src) {
    nand_ctrl.op_error = 1;
  } else if (nand_ctrl.state != 4) {
    nand_ctrl.op_error = 1;
  } else {
    for (uint32_t i = 0; i < count; ++i) {
      if (nand_ctrl.state == 4) {
        if (nand_ctrl.col_addr <= 527u) {
          nand_ctrl.page_buf[nand_ctrl.col_addr] &= tmp[i];
          nand_ctrl.dirty_page = 1;
          nand_ctrl.col_addr += 1u;
        } else {
          nand_ctrl.op_error = 1;
        }
      } else {
        nand_ctrl.status_byte = 0x41u;
        nand_ctrl.op_error = 1;
      }
    }
  }

  io_regs[901] |= 0x8000u;
  io_regs[899] &= 0x7FFFu;
}

void HardwareState::write_word(uint32_t addr, uint16_t val) {
  uint32_t a = addr & 0x3FFFFFu;
  if (a < INT_RAM_WORDS) {
    int_ram[a] = val;
    if (a == 3080u && val != 0 && (initial_boot & 1u) == 0) {
      battery_settings_ready = 1;
    }
    return;
  }

  if ((a & 0x3FF000u) == 0x007000u) {
    uint16_t io = static_cast<uint16_t>(a - 0x7000u);

    if (io == 0x00A0u) {
      if (static_cast<int16_t>(val) < 0) {
        io_regs[0x0A0] &= 0x7FFFu;
        key_irq_pending = 0;
      }
      return;
    }
    if (io == 0x00B2u) {
      uint16_t old = timebase_ctrl;
      uint16_t next = static_cast<uint16_t>((old & 0x9FFCu) | (val & 0x6003u));
      if (val & 0x8000u) {
        next &= 0x7FFFu;
      }
      timebase_ctrl = next;
      if (((next ^ old) & 0x2003u) != 0) {
        timebase_acc = 0;
      }
      return;
    }
    if (io == 0x01F0u) {
      bswap_input = val;
      io_regs[0x1F0] = static_cast<uint16_t>((val << 8) | (val >> 8));
      return;
    }
    if (io >= 0x0060u && io < 0x007Cu) {
      uint32_t port = (io - 0x0060u) >> 3;
      uint32_t reg = io & 7u;
      if (reg <= 3u) {
        uint16_t masked = static_cast<uint16_t>(val & kGpioMasks[port]);
        if (reg == 0 || reg == 1) gpio_buf[port] = masked;
        else if (reg == 2) gpio_dir[port] = masked;
        else if (reg == 3) gpio_attrib[port] = masked;
        if (port == 1) {
          update_beeper_from_port_b();
        }
      }
      return;
    }
    if (io >= 0x0050u && io < 0x0056u) {
      uint32_t sub = io - 0x0050u;
      switch (sub) {
        case 0:
          nand_ctrl.ctrl = val & 0x7FFFu;
          return;
        case 1: {
          uint8_t cmd = static_cast<uint8_t>(val & 0xFFu);
          nand_ctrl.cmd_reg = cmd;
          nand_ctrl.read_latch = (nand_ctrl.ctrl & 0x4000u) ? 0xFFFFu : 0x00FFu;
          uint8_t prev_state = nand_ctrl.state;
          switch (cmd) {
            case 0x00:
            case 0x01:
            case 0x50: {
              uint16_t col = (cmd == 0x00) ? 0u : (cmd == 0x01 ? 256u : 512u);
              nand_ctrl.page_addr = 0;
              nand_ctrl.col_addr = col;
              nand_ctrl.state = 1;
              nand_ctrl.addr_phase = 0;
              return;
            }
            case 0x80: {
              std::memset(nand_ctrl.page_buf, 0xFF, sizeof(nand_ctrl.page_buf));
              nand_ctrl.dirty_page = 0;
              bool keep_col = (prev_state == 1 && nand_ctrl.addr_phase == 0);
              nand_ctrl.op_error = keep_col ? 0 : 1;
              if (!keep_col) nand_ctrl.col_addr = 0;
              nand_ctrl.page_addr = 0;
              nand_ctrl.state = 3;
              nand_ctrl.addr_phase = 0;
              return;
            }
            case 0x10: {
              uint8_t st = 0x41u;
              size_t base = static_cast<size_t>(nand_ctrl.page_addr) * 528u;
              if (base < nand.size() && base + 528u <= nand.size() &&
                  prev_state == 4 && nand_ctrl.addr_phase == 3 &&
                  (nand_ctrl.dirty_page & 1u) != 0 && (nand_ctrl.op_error & 1u) == 0) {
                bool changed = false;
                for (size_t i = 0; i < 528u; ++i) {
                  uint8_t old_b = nand[base + i];
                  uint8_t new_b = static_cast<uint8_t>(old_b & nand_ctrl.page_buf[i]);
                  nand[base + i] = new_b;
                  if (new_b != old_b) changed = true;
                }
                st = 0x40u;
                if (changed) {
                  nand_ctrl.nand_dirty = 1;
                  nand_ctrl.write_count += 1;
                }
              }
              nand_ctrl.status_byte = st;
              std::memset(nand_ctrl.page_buf, 0xFF, sizeof(nand_ctrl.page_buf));
              nand_ctrl.dirty_page = 0;
              nand_ctrl.op_error = 0;
              nand_ctrl.state = 0;
              nand_ctrl.addr_phase = 0;
              break;
            }
            case 0x60: {
              std::memset(nand_ctrl.page_buf, 0xFF, sizeof(nand_ctrl.page_buf));
              nand_ctrl.col_addr = 0;
              nand_ctrl.dirty_page = 0;
              nand_ctrl.op_error = 0;
              nand_ctrl.page_addr = 0;
              nand_ctrl.state = 5;
              nand_ctrl.addr_phase = 0;
              return;
            }
            case 0xD0: {
              uint8_t st = 0x41u;
              if (prev_state == 6 && nand_ctrl.addr_phase == 2 && nand_ctrl.op_error == 0) {
                uint32_t blk_page = nand_ctrl.page_addr & 0x0FFFFFE0u;
                size_t base = static_cast<size_t>(blk_page) * 528u;
                if (base + 16896u <= nand.size()) {
                  bool changed = false;
                  for (size_t i = 0; i < 16896u; ++i) {
                    if (nand[base + i] != 0xFFu) {
                      changed = true;
                      break;
                    }
                  }
                  std::memset(nand.data() + base, 0xFF, 16896u);
                  if (changed) {
                    nand_ctrl.nand_dirty = 1;
                    nand_ctrl.write_count += 1;
                  }
                  st = 0x40u;
                }
              }
              nand_ctrl.state = 0;
              nand_ctrl.addr_phase = 0;
              nand_ctrl.status_byte = st;
              nand_ctrl.dirty_page = 0;
              nand_ctrl.op_error = 0;
              break;
            }
            case 0x70: {
              if (prev_state >= 3 && prev_state <= 6) {
                nand_ctrl.status_byte = 0x41u;
              }
              nand_ctrl.dirty_page = 0;
              nand_ctrl.op_error = 0;
              nand_ctrl.state = 7;
              return;
            }
            case 0xFF: {
              std::memset(nand_ctrl.page_buf, 0xFF, sizeof(nand_ctrl.page_buf));
              nand_ctrl.page_addr = 0;
              nand_ctrl.col_addr = 0;
              nand_ctrl.status_byte = 0x40u;
              nand_ctrl.state = 0;
              nand_ctrl.addr_phase = 0;
              nand_ctrl.dirty_page = 0;
              nand_ctrl.op_error = 0;
              return;
            }
            default: {
              std::memset(nand_ctrl.page_buf, 0xFF, sizeof(nand_ctrl.page_buf));
              nand_ctrl.status_byte = 0x41u;
              nand_ctrl.state = 0;
              nand_ctrl.addr_phase = 0;
              nand_ctrl.dirty_page = 0;
              nand_ctrl.op_error = 0;
              return;
            }
          }
          break;
        }
        case 2: {
          nand_ctrl.addr_reg = val;
          nand_ctrl.address_byte(static_cast<uint8_t>(val & 0xFFu));
          if (nand_ctrl.ctrl & 0x4000u) {
            nand_ctrl.address_byte(static_cast<uint8_t>((val >> 8) & 0xFFu));
          }
          return;
        }
        case 3: {
          uint8_t b = static_cast<uint8_t>(val & 0xFFu);
          nand_ctrl.write_reg = b;
          if (nand_ctrl.state != 4) {
            nand_ctrl.status_byte = 0x41u;
            nand_ctrl.op_error = 1;
            return;
          }
          if (nand_ctrl.col_addr > 527u) {
            nand_ctrl.op_error = 1;
            return;
          }
          nand_ctrl.page_buf[nand_ctrl.col_addr] &= b;
          nand_ctrl.dirty_page = 1;
          nand_ctrl.col_addr += 1u;
          return;
        }
        case 4: {
          nand_ctrl.read_trig = val;
          if (nand_ctrl.state == 2 && nand_ctrl.addr_phase == 3) {
            uint8_t lo = nand_ctrl.read_byte(nand);
            nand_ctrl.read_latch = lo;
            if (nand_ctrl.ctrl & 0x4000u) {
              uint8_t hi = nand_ctrl.read_byte(nand);
              nand_ctrl.read_latch = static_cast<uint16_t>((static_cast<uint16_t>(hi) << 8) | lo);
            }
          } else {
            nand_ctrl.read_latch = (nand_ctrl.ctrl & 0x4000u) ? 0xFFFFu : 0x00FFu;
          }
          return;
        }
        default:
          return;
      }
      // Fallthrough only from 0x10 / 0xD0? Neither falls into DMA/sleep since io is 0x51.
      return;
    }
    if (io >= 0x0100u && io < 0x010Au) {
      uart.write(static_cast<uint16_t>(io - 0x0100u), val);
      return;
    }
    if ((io >= 0x0120u && io < 0x0127u) || (io >= 0x0134u && io < 0x0138u)) {
      rtc.write(io, val);
      return;
    }
    if (io == 200 || io == 202 || io == 208 || io == 210 || io == 224 ||
        (io >= 240 && io <= 242) || (io >= 248 && io <= 250)) {
      audio.write(io, val);
      return;
    }

    // Store generic io_reg first, then check special side-effect registers
    io_regs[io] = val;

    if (io == 0x0383u) { // 29571 = NAND Write DMA trigger
      if (val & 0x8000u) {
        nand_write_dma();
      }
      return;
    }
    if (io == 0x0384u) { // 29572 = NAND Read DMA trigger
      if (val & 0x8000u) {
        nand_read_dma();
        io_regs[0x0384] &= 0x7FFFu;
      }
      return;
    }
    if (io == 0x0385u) { // 29573 = NAND Write DMA status ack
      if (val & 0x8000u) {
        io_regs[0x0385] &= 0x7FFFu;
      }
      return;
    }
    if (io == 0x0386u) { // 29574 = NAND Read DMA status ack
      if (val & 0x8000u) {
        io_regs[0x0386] &= 0x7FFFu;
      }
      return;
    }
    if (io == 0x000Cu) { // 28684 = HALT / SLEEP
      if (val == 0x5005u) {
        if (sync_datetime_pending == 1) {
          sync_datetime_now();
        }
        halt_requested = 1;
      }
      return;
    }
    if (io == 0x000Du) { // 28685 = POWER OFF / COLD-BOOT HANDOFF
      if (val == 0x500Au) {
        if (initial_boot == 0) {
          powered_off = 1;
        } else {
          reset_requested = 1;
          initial_boot = 0;
          reset_peripherals_for_reboot();
        }
      }
      return;
    }
    return;
  }

  // Page 12 writable NOR flash (0x120000..0x12FFFF)
  if ((a & 0x3F0000u) == 0x120000u) {
    uint32_t off = a - 0x120000u;
    if (off >= page12.size()) return;
    uint8_t st = page12_flash_state;
    if (val == 0x00F0u && st != 6) {
      page12_flash_state = 0;
      return;
    }
    switch (st) {
      case 0:
        page12_flash_state = (off == 0x0555u && val == 0x00AAu) ? 1 : 0;
        break;
      case 1:
        if (off == 0x02AAu && val == 0x0055u) page12_flash_state = 2;
        else page12_flash_state = (off == 0x0555u && val == 0x00AAu) ? 1 : 0;
        break;
      case 2:
        if (off == 0x0555u && val == 0x00A0u) page12_flash_state = 6;
        else if (off == 0x0555u && val == 0x0080u) page12_flash_state = 3;
        else if (off == 0x0555u && val == 0x00AAu) page12_flash_state = 1;
        else page12_flash_state = 0;
        break;
      case 3:
        page12_flash_state = (off == 0x0555u && val == 0x00AAu) ? 4 : 0;
        break;
      case 4:
        if (off == 0x02AAu && val == 0x0055u) page12_flash_state = 5;
        else page12_flash_state = (off == 0x0555u && val == 0x00AAu) ? 1 : 0;
        break;
      case 5:
        if (val == 0x0030u) {
          uint32_t sec_base = off & 0x8000u;
          bool changed = false;
          for (uint32_t i = 0; i < 32768u; ++i) {
            if (page12[sec_base + i] != 0xFFFFu) {
              changed = true;
              break;
            }
          }
          if (changed) {
            std::fill_n(page12.begin() + sec_base, 32768u, 0xFFFFu);
            page12_dirty = 1;
            page12_write_count += 1;
          }
          page12_flash_state = 0;
        } else {
          page12_flash_state = (off == 0x0555u && val == 0x00AAu) ? 1 : 0;
        }
        break;
      case 6: {
        uint16_t old_w = page12[off];
        uint16_t new_w = static_cast<uint16_t>(old_w & val);
        if (new_w != old_w) {
          page12[off] = new_w;
          page12_dirty = 1;
          page12_write_count += 1;
        }
        page12_flash_state = 0;
        break;
      }
      default:
        page12_flash_state = 0;
        break;
    }
    return;
  }

  // External RAM (0x130000..0x14FFFF)
  if (a >= 0x130000u && a < 0x150000u) {
    ext_ram[a - 0x130000u] = val;
    return;
  }
}

void HardwareState::advance_cycles(uint64_t cycles) {
  rtc.advance(cycles);
  audio.advance(cycles);
  uart.advance(cycles);

  if (timebase_ctrl & 0x2000u) {
    uint32_t shift = (timebase_ctrl & 3u) + 7u;
    timebase_acc = sat_add_u64(timebase_acc, cycles << shift);
    if (timebase_acc >= CPU_CLOCK_HZ) {
      timebase_ctrl |= 0x8000u;
      timebase_acc %= CPU_CLOCK_HZ;
    }
  }
}

void HardwareState::render_lcd() {
  if (powered_off) {
    std::memset(lcd_rgba.data(), 0xFF, lcd_rgba.size());
    std::memset(aux_lcd, 0, sizeof(aux_lcd));
    return;
  }

  bool gray4 = is_grayscale_mode();
  if (gray4) {
    constexpr uint32_t words_per_row = 40; // 160 >> 2
    for (uint32_t y = 0; y < LCD_HEIGHT; ++y) {
      uint32_t row_off = y * words_per_row;
      uint32_t w0_idx = 0x8000u | row_off;
      aux_lcd[y] = (w0_idx < ext_ram.size() && ext_ram[w0_idx] > 0x0FFFu) ? 1u : 0u;

      uint8_t* dst = lcd_rgba.data() + y * LCD_WIDTH * 4;
      dst[0] = 255; dst[1] = 255; dst[2] = 255; dst[3] = 255;
      for (uint32_t x = 1; x < LCD_WIDTH; ++x) {
        uint32_t w_idx = 0x8000u + row_off + (x >> 2);
        uint16_t word = (w_idx < ext_ram.size()) ? ext_ram[w_idx] : 0u;
        uint32_t shift = ((~x) & 3u) << 2;
        uint32_t nib = (word >> shift) & 0x0Fu;
        uint8_t gray = static_cast<uint8_t>(255u - nib * 17u);
        uint8_t* p = dst + x * 4;
        p[0] = gray; p[1] = gray; p[2] = gray; p[3] = 255;
      }
    }
  } else {
    constexpr uint32_t words_per_row = 10; // 160 >> 4
    for (uint32_t y = 0; y < LCD_HEIGHT; ++y) {
      uint32_t row_off = y * words_per_row;
      uint32_t w0_idx = 0x8000u | row_off;
      aux_lcd[y] = (w0_idx < ext_ram.size() && (ext_ram[w0_idx] & 0x8000u) != 0) ? 1u : 0u;

      uint8_t* dst = lcd_rgba.data() + y * LCD_WIDTH * 4;
      dst[0] = 255; dst[1] = 255; dst[2] = 255; dst[3] = 255;
      for (uint32_t x = 1; x < LCD_WIDTH; ++x) {
        uint32_t w_idx = 0x8000u + row_off + (x >> 4);
        uint16_t word = (w_idx < ext_ram.size()) ? ext_ram[w_idx] : 0u;
        uint32_t shift = (~x) & 15u;
        uint8_t gray = ((word >> shift) & 1u) ? 0u : 255u;
        uint8_t* p = dst + x * 4;
        p[0] = gray; p[1] = gray; p[2] = gray; p[3] = 255;
      }
    }
  }
}

bool ilava_tag_to_matrix(uint8_t tag, uint8_t& out_row, uint8_t& out_col) {
  switch (tag) {
    case 13:  out_row = 0; out_col = 7; return true; // ENTER
    case 14:  out_row = 6; out_col = 7; return true; // PGDN
    case 16:  out_row = 2; out_col = 6; return true; // KEY 0x10 (中英数/SHIFT)
    case 17:  out_row = 3; out_col = 6; return true; // KEY 0x11 (输入法/CAPS)
    case 18:  out_row = 4; out_col = 6; return true; // KEY 0x12 (发音)
    case 19:  out_row = 5; out_col = 7; return true; // PGUP
    case 20:  out_row = 1; out_col = 7; return true; // UP
    case 21:  out_row = 2; out_col = 7; return true; // DOWN
    case 22:  out_row = 4; out_col = 7; return true; // RIGHT
    case 23:  out_row = 3; out_col = 7; return true; // LEFT
    case 25:  out_row = 7; out_col = 7; return true; // HELP
    case 26:  out_row = 5; out_col = 6; return true; // KEY 0x1A (符号/0)
    case 27:  out_row = 6; out_col = 6; return true; // ESC
    case 28:  out_row = 0; out_col = 1; return true; // F1
    case 29:  out_row = 1; out_col = 1; return true; // F2
    case 30:  out_row = 2; out_col = 1; return true; // F3
    case 31:  out_row = 3; out_col = 1; return true; // F4
    case 32:  out_row = 7; out_col = 6; return true; // SPACE
    case '-': out_row = 1; out_col = 6; return true;
    case '.': out_row = 1; out_col = 5; return true;
    case '0': out_row = 5; out_col = 2; return true;
    case '1': out_row = 4; out_col = 1; return true;
    case '2': out_row = 5; out_col = 1; return true;
    case '3': out_row = 6; out_col = 1; return true;
    case '4': out_row = 7; out_col = 1; return true;
    case '5': out_row = 0; out_col = 2; return true;
    case '6': out_row = 1; out_col = 2; return true;
    case '7': out_row = 2; out_col = 2; return true;
    case '8': out_row = 3; out_col = 2; return true;
    case '9': out_row = 4; out_col = 2; return true;
    case 'A': case 'a': out_row = 0; out_col = 4; return true;
    case 'B': case 'b': out_row = 6; out_col = 5; return true;
    case 'C': case 'c': out_row = 4; out_col = 5; return true;
    case 'D': case 'd': out_row = 2; out_col = 4; return true;
    case 'E': case 'e': out_row = 0; out_col = 3; return true;
    case 'F': case 'f': out_row = 3; out_col = 4; return true;
    case 'G': case 'g': out_row = 4; out_col = 4; return true;
    case 'H': case 'h': out_row = 5; out_col = 4; return true;
    case 'I': case 'i': out_row = 5; out_col = 3; return true;
    case 'J': case 'j': out_row = 6; out_col = 4; return true;
    case 'K': case 'k': out_row = 7; out_col = 4; return true;
    case 'L': case 'l': out_row = 0; out_col = 5; return true;
    case 'M': case 'm': out_row = 0; out_col = 6; return true;
    case 'N': case 'n': out_row = 7; out_col = 5; return true;
    case 'O': case 'o': out_row = 6; out_col = 3; return true;
    case 'P': case 'p': out_row = 7; out_col = 3; return true;
    case 'Q': case 'q': out_row = 6; out_col = 2; return true;
    case 'R': case 'r': out_row = 1; out_col = 3; return true;
    case 'S': case 's': out_row = 1; out_col = 4; return true;
    case 'T': case 't': out_row = 2; out_col = 3; return true;
    case 'U': case 'u': out_row = 4; out_col = 3; return true;
    case 'V': case 'v': out_row = 5; out_col = 5; return true;
    case 'W': case 'w': out_row = 7; out_col = 2; return true;
    case 'X': case 'x': out_row = 3; out_col = 5; return true;
    case 'Y': case 'y': out_row = 3; out_col = 3; return true;
    case 'Z': case 'z': out_row = 2; out_col = 5; return true;
    case 128: out_row = 0; out_col = 0; return true;
    case 129: out_row = 1; out_col = 0; return true;
    case 130: out_row = 2; out_col = 0; return true;
    case 131: out_row = 3; out_col = 0; return true;
    case 132: out_row = 4; out_col = 0; return true;
    case 133: out_row = 5; out_col = 0; return true;
    case 134: out_row = 6; out_col = 0; return true;
    case 135: out_row = 7; out_col = 0; return true;
    default: return false;
  }
}

void HardwareState::set_key_matrix_raw(const uint8_t next_matrix[8]) {
  uint8_t old_matrix[8];
  std::memcpy(old_matrix, key_matrix, 8);
  std::memcpy(key_matrix, next_matrix, 8);

  if (std::memcmp(old_matrix, next_matrix, 8) == 0) {
    return;
  }

  if (powered_off) {
    // Check wake-up shortcut keys in col 0 (rows 0, 1, 2, 3, 4, 5, 7)
    static constexpr uint8_t kWakeRows[7] = {0, 1, 2, 3, 4, 5, 7};
    for (uint8_t r : kWakeRows) {
      if (next_matrix[r] & 1u) {
        reset_requested = 1;
        powered_off = 0;
        uint16_t mask = static_cast<uint16_t>(1u << r);
        gpio_attrib[2] = mask;
        gpio_dir[2] = mask;
        gpio_buf[2] = mask;
        io_regs[0x0A0] |= 0x8000u;
        io_regs[6] &= static_cast<uint16_t>(~0x001Fu);
        return;
      }
    }
    return;
  }

  uint8_t old_cols = 0;
  uint8_t new_cols = 0;
  for (int i = 0; i < 8; ++i) {
    old_cols |= old_matrix[i];
    new_cols |= next_matrix[i];
  }

  bool trigger = false;
  if (gpio_wake_armed[0]) {
    auto map_a = [](uint8_t c) -> uint32_t {
      return (((static_cast<uint32_t>(c) << 8) | c) & 0x100Fu) |
             ((static_cast<uint32_t>(c) << 9) & 0xC000u);
    };
    if (((map_a(new_cols) ^ map_a(old_cols)) & ~static_cast<uint32_t>(gpio_dir[0])) != 0) {
      trigger = true;
    }
  }
  if (!trigger && gpio_wake_armed[1] == 1) {
    if (((static_cast<uint32_t>(new_cols ^ old_cols) << 2) &
         ~static_cast<uint32_t>(gpio_dir[1]) & 0x0200u) != 0) {
      trigger = true;
    }
  }

  if (trigger) {
    key_irq_pending = 1;
    gpio_wake_armed[0] = 0;
    gpio_wake_armed[1] = 0;
    io_regs[0x0A0] |= 0x8000u;
  }
}

void HardwareState::set_keys_down(const uint8_t* tags, size_t len) {
  uint8_t next_matrix[8]{};
  for (size_t i = 0; i < len; ++i) {
    uint8_t r = 0, c = 0;
    if (ilava_tag_to_matrix(tags[i], r, c)) {
      next_matrix[r] |= static_cast<uint8_t>(1u << c);
    }
  }
  set_key_matrix_raw(next_matrix);
}

} // namespace tc800
