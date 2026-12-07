#include "tc800_core.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace tc800 {

static uint64_t fnv1a_64(const uint8_t* data, size_t len) {
  uint64_t h = 14695981039346656037ULL;
  for (size_t i = 0; i < len; ++i) {
    h ^= static_cast<uint64_t>(data[i]);
    h *= 1099511628211ULL;
  }
  return h;
}

bool Tc800Machine::init(const uint8_t* nor_bytes, size_t nor_len,
                        const uint8_t* nand_bytes, size_t nand_len,
                        const uint8_t* page12_bytes, size_t page12_len,
                        std::string* err_out) {
  if (!nor_bytes || nor_len != NOR_BYTE_SIZE) {
    if (err_out) *err_out = "invalid TC800 NOR size (expected 2490368 bytes)";
    return false;
  }
  if (!nand_bytes || nand_len != NAND_BYTE_SIZE) {
    if (err_out) *err_out = "invalid TC800 NAND size (expected 34603008 bytes)";
    return false;
  }
  if (!page12_bytes || page12_len != PAGE12_BYTE_SIZE) {
    if (err_out) *err_out = "invalid TC800 page12 size (expected 131072 bytes)";
    return false;
  }

  nor_fingerprint_ = fnv1a_64(nor_bytes, nor_len);

  hw_.nor.resize(NOR_WORD_SIZE);
  for (size_t i = 0; i < NOR_WORD_SIZE; ++i) {
    hw_.nor[i] = static_cast<uint16_t>(nor_bytes[i * 2] | (static_cast<uint16_t>(nor_bytes[i * 2 + 1]) << 8));
  }

  hw_.nand.assign(nand_bytes, nand_bytes + nand_len);

  hw_.page12.resize(PAGE12_WORD_SIZE);
  for (size_t i = 0; i < PAGE12_WORD_SIZE; ++i) {
    hw_.page12[i] = static_cast<uint16_t>(page12_bytes[i * 2] | (static_cast<uint16_t>(page12_bytes[i * 2 + 1]) << 8));
  }

  hw_.init_buffers();

  uint16_t reset_vec = hw_.nor[65527u]; // byte offset 131054 = word 0xFFF7
  cpu_.reset(reset_vec);
  total_cycles_ = 0;
  status_ = MachineStatus::Running;
  last_error_.clear();
  return true;
}

void Tc800Machine::reset() {
  uint16_t saved_batt[BATTERY_SETTINGS_WORDS]{};
  bool has_batt = false;
  if (hw_.initial_boot == 1) {
    if (hw_.staged_battery_valid & 1u) {
      std::memcpy(saved_batt, hw_.staged_battery_words, sizeof(saved_batt));
      has_batt = true;
    }
  } else if (hw_.int_ram.size() > 3080u) {
    for (size_t i = 0; i < BATTERY_SETTINGS_WORDS; ++i) {
      saved_batt[i] = hw_.int_ram[3068u + i];
    }
    has_batt = true;
  }

  hw_.init_buffers();

  if (has_batt) {
    hw_.staged_battery_valid = 1;
    std::memcpy(hw_.staged_battery_words, saved_batt, sizeof(saved_batt));
  }

  uint16_t reset_vec = (hw_.nor.size() > 65527u) ? hw_.nor[65527u] : 0xFFFFu;
  cpu_.reset(reset_vec);
  total_cycles_ = 0;
  status_ = MachineStatus::Running;
  last_error_.clear();
}

void Tc800Machine::power_off() {
  hw_.powered_off = 1;
  status_ = MachineStatus::PoweredOff;
  hw_.render_lcd();
}

void Tc800Machine::sync_host_datetime() {
  hw_.sync_datetime_pending = 1;
}

void Tc800Machine::apply_reset_if_requested() {
  if (!hw_.reset_requested) return;
  hw_.reset_requested = 0;
  uint16_t reset_vec = (hw_.nor.size() > 65527u) ? hw_.nor[65527u] : 0xFFFFu;
  cpu_.reset(reset_vec);
  status_ = hw_.powered_off ? MachineStatus::PoweredOff : MachineStatus::Running;
}

void Tc800Machine::set_keys_down(const uint8_t* tags, size_t len) {
  MachineStatus prev = status_;
  hw_.set_keys_down(tags, len);
  apply_reset_if_requested();
  if (hw_.powered_off) {
    status_ = MachineStatus::PoweredOff;
  } else if (status_ == MachineStatus::PoweredOff) {
    status_ = MachineStatus::Running;
  }
  if (prev == MachineStatus::PoweredOff && !hw_.powered_off) {
    hw_.sync_datetime_pending = 1;
  }
}

void Tc800Machine::set_key_matrix_raw(const uint8_t matrix[8]) {
  MachineStatus prev = status_;
  hw_.set_key_matrix_raw(matrix);
  apply_reset_if_requested();
  if (hw_.powered_off) {
    status_ = MachineStatus::PoweredOff;
  } else if (status_ == MachineStatus::PoweredOff) {
    status_ = MachineStatus::Running;
  }
  if (prev == MachineStatus::PoweredOff && !hw_.powered_off) {
    hw_.sync_datetime_pending = 1;
  }
}

void Tc800Machine::update_irq_lines() {
  uint16_t aud_irq = (hw_.audio.ch_ctrl[0] | hw_.audio.ch_ctrl[1]) & 0x8000u;
  uint16_t rtc_en = hw_.rtc.enable & hw_.rtc.status;
  uint8_t irq0 = aud_irq ? 1u : 0u;
  uint8_t irq4 = (hw_.audio.timer_a_ctrl >= 0xC000u) ? 1u : 0u;
  uint8_t irq5 = hw_.key_irq_pending & 1u;
  uint8_t irq6 = (((rtc_en & 0x0100u) != 0) || (hw_.timebase_ctrl >= 0xC000u)) ? 1u : 0u;
  uint8_t irq7 = (((rtc_en & 0x040Fu) != 0)) ? 1u : 0u;

  cpu_.irq_lines[0] = irq0;
  cpu_.irq_lines[1] = 0;
  cpu_.irq_lines[2] = 0;
  cpu_.irq_lines[3] = 0;
  cpu_.irq_lines[4] = irq4;
  cpu_.irq_lines[5] = irq5;
  cpu_.irq_lines[6] = irq6;
  cpu_.irq_lines[7] = irq7;
}

uint64_t Tc800Machine::run_cycles(uint64_t max_cycles) {
  if (max_cycles == 0 ||
      (status_ != MachineStatus::Running && status_ != MachineStatus::Halted)) {
    return 0;
  }

  uint64_t start_cycles = total_cycles_;
  uint8_t last_powered_off = hw_.powered_off;

  while (total_cycles_ - start_cycles < max_cycles) {
    apply_reset_if_requested();
    last_powered_off = hw_.powered_off;
    if (hw_.powered_off) {
      status_ = MachineStatus::PoweredOff;
      break;
    }

    update_irq_lines();

    if (cpu_.halted == 1) {
      bool any_pending = (cpu_.irq_lines[0] | cpu_.irq_lines[4] |
                          cpu_.irq_lines[5] | cpu_.irq_lines[6] |
                          cpu_.irq_lines[7]) != 0;
      if (!any_pending) {
        uint64_t remaining = max_cycles - (total_cycles_ - start_cycles);
        uint64_t jump = std::min<uint64_t>(remaining, 50400ULL);
        if (jump == 0) jump = 1;
        hw_.advance_cycles(jump);
        status_ = MachineStatus::Halted;
        total_cycles_ += jump;
        continue;
      }

      uint32_t cycles = 1u;
      if (cpu_.irq_enable == 1 && (cpu_.in_irq != 1 || cpu_.nested_irq == 1)) {
        for (uint8_t i = 0; i < 8; ++i) {
          if (cpu_.irq_lines[i] == 1 && i < cpu_.pri) {
            enter_irq(i);
            cycles = 8u;
            break;
          }
        }
      }
      hw_.advance_cycles(cycles);
      if (hw_.halt_requested) {
        hw_.halt_requested = 0;
        cpu_.halted = 1;
      }
      total_cycles_ += cycles;
      status_ = cpu_.halted ? MachineStatus::Halted : MachineStatus::Running;
      continue;
    }

    uint32_t cycles = 1u;
    std::string fault;
    if (!step_cpu(cycles, fault)) {
      last_error_ = fault;
      status_ = MachineStatus::Faulted;
      break;
    }

    if (cycles < 1u) cycles = 1u;
    hw_.advance_cycles(cycles);
    if (hw_.halt_requested) {
      hw_.halt_requested = 0;
      cpu_.halted = 1;
    }
    total_cycles_ += cycles;
    status_ = cpu_.halted ? MachineStatus::Halted : MachineStatus::Running;
  }

  apply_reset_if_requested();
  if (hw_.powered_off) {
    status_ = MachineStatus::PoweredOff;
  } else if (last_powered_off && !hw_.powered_off) {
    status_ = MachineStatus::Running;
  }

  hw_.render_lcd();
  return total_cycles_ - start_cycles;
}

size_t Tc800Machine::drain_audio_interleaved(int16_t* dst, size_t max_frames) {
  size_t avail_frames = hw_.audio.pcm_queue.size() / 2;
  size_t frames = std::min(avail_frames, max_frames);
  for (size_t i = 0; i < frames * 2; ++i) {
    dst[i] = hw_.audio.pcm_queue.front();
    hw_.audio.pcm_queue.pop_front();
  }
  return frames;
}

std::vector<uint8_t> Tc800Machine::export_page12_bytes() const {
  std::vector<uint8_t> out(hw_.page12.size() * 2);
  for (size_t i = 0; i < hw_.page12.size(); ++i) {
    out[i * 2] = static_cast<uint8_t>(hw_.page12[i] & 0xFFu);
    out[i * 2 + 1] = static_cast<uint8_t>(hw_.page12[i] >> 8);
  }
  return out;
}

// ---------------- Native Save/Load State ----------------

namespace {
static constexpr char kStateMagic[8] = {'T', 'C', '8', '0', '0', 'S', 'T', '1'};

template <typename T>
void write_pod(std::vector<uint8_t>& out, const T& v) {
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
  out.insert(out.end(), p, p + sizeof(T));
}

template <typename T>
bool read_pod(const uint8_t* data, size_t len, size_t& pos, T& v) {
  if (pos + sizeof(T) > len) return false;
  std::memcpy(&v, data + pos, sizeof(T));
  pos += sizeof(T);
  return true;
}

void write_bytes(std::vector<uint8_t>& out, const void* ptr, size_t n) {
  const uint8_t* p = reinterpret_cast<const uint8_t*>(ptr);
  out.insert(out.end(), p, p + n);
}

bool read_bytes(const uint8_t* data, size_t len, size_t& pos, void* ptr, size_t n) {
  if (pos + n > len) return false;
  std::memcpy(ptr, data + pos, n);
  pos += n;
  return true;
}
} // namespace

bool Tc800Machine::save_state(std::vector<uint8_t>& out) const {
  out.clear();
  out.reserve(512 * 1024);
  write_bytes(out, kStateMagic, 8);
  write_pod(out, nor_fingerprint_);
  write_pod(out, total_cycles_);
  uint8_t st = static_cast<uint8_t>(status_);
  write_pod(out, st);

  // CPU
  write_pod(out, cpu_);

  // Hardware scalar & fixed arrays
  write_pod(out, hw_.rtc);
  write_pod(out, hw_.nand_ctrl);
  write_pod(out, hw_.page12_flash_state);
  write_pod(out, hw_.page12_dirty);
  write_pod(out, hw_.page12_write_count);
  write_bytes(out, hw_.key_matrix, sizeof(hw_.key_matrix));
  write_bytes(out, hw_.gpio_buf, sizeof(hw_.gpio_buf));
  write_bytes(out, hw_.gpio_dir, sizeof(hw_.gpio_dir));
  write_bytes(out, hw_.gpio_attrib, sizeof(hw_.gpio_attrib));
  write_bytes(out, hw_.gpio_latch, sizeof(hw_.gpio_latch));
  write_bytes(out, hw_.gpio_wake_armed, sizeof(hw_.gpio_wake_armed));
  write_pod(out, hw_.timebase_acc);
  write_pod(out, hw_.timebase_ctrl);
  write_pod(out, hw_.bswap_input);
  write_pod(out, hw_.key_irq_pending);
  write_pod(out, hw_.initial_boot);
  write_pod(out, hw_.battery_settings_ready);
  write_pod(out, hw_.powered_off);
  write_pod(out, hw_.sync_datetime_pending);
  write_pod(out, hw_.reset_requested);
  write_pod(out, hw_.halt_requested);
  write_pod(out, hw_.staged_battery_valid);
  write_bytes(out, hw_.staged_battery_words, sizeof(hw_.staged_battery_words));

  // Audio registers (omit PCM queue)
  write_bytes(out, hw_.audio.fifo, sizeof(hw_.audio.fifo));
  write_bytes(out, hw_.audio.fifo_read_idx, sizeof(hw_.audio.fifo_read_idx));
  write_bytes(out, hw_.audio.fifo_write_idx, sizeof(hw_.audio.fifo_write_idx));
  write_bytes(out, hw_.audio.fifo_count, sizeof(hw_.audio.fifo_count));
  write_pod(out, hw_.audio.timer_a_acc);
  write_pod(out, hw_.audio.timer_b_acc);
  write_pod(out, hw_.audio.sample_acc);
  write_bytes(out, hw_.audio.ch_ctrl, sizeof(hw_.audio.ch_ctrl));
  write_bytes(out, hw_.audio.ch_fifo_ctrl, sizeof(hw_.audio.ch_fifo_ctrl));
  write_bytes(out, hw_.audio.ch_dac, sizeof(hw_.audio.ch_dac));
  write_pod(out, hw_.audio.timer_a_ctrl);
  write_pod(out, hw_.audio.timer_a_preload);
  write_pod(out, hw_.audio.timer_b_ctrl);
  write_pod(out, hw_.audio.timer_b_preload);
  write_pod(out, hw_.audio.global_ctrl);
  write_pod(out, hw_.audio.beeper_level);

  // UART registers
  write_pod(out, hw_.uart.rx_period);
  write_pod(out, hw_.uart.rx_timer);
  write_pod(out, hw_.uart.tx_timer);
  write_bytes(out, hw_.uart.regs, sizeof(hw_.uart.regs));
  write_pod(out, hw_.uart.tx_busy);
  write_pod(out, hw_.uart.tx_byte);

  // RAM & IO regs (int_ram 16KB, ext_ram 256KB, io_regs 8KB)
  write_bytes(out, hw_.int_ram.data(), hw_.int_ram.size() * sizeof(uint16_t));
  write_bytes(out, hw_.ext_ram.data(), hw_.ext_ram.size() * sizeof(uint16_t));
  write_bytes(out, hw_.io_regs.data(), hw_.io_regs.size() * sizeof(uint16_t));
  return true;
}

bool Tc800Machine::load_state(const uint8_t* data, size_t len, std::string* err_out) {
  size_t pos = 0;
  char magic[8]{};
  if (!read_bytes(data, len, pos, magic, 8) || std::memcmp(magic, kStateMagic, 8) != 0) {
    if (err_out) *err_out = "invalid TC800 state magic";
    return false;
  }
  uint64_t fp = 0;
  if (!read_pod(data, len, pos, fp) || fp != nor_fingerprint_) {
    if (err_out) *err_out = "TC800 state NOR fingerprint mismatch";
    return false;
  }
  uint64_t tot_cyc = 0;
  uint8_t st = 0;
  if (!read_pod(data, len, pos, tot_cyc) || !read_pod(data, len, pos, st)) {
    if (err_out) *err_out = "truncated TC800 state header";
    return false;
  }

  CpuState new_cpu{};
  if (!read_pod(data, len, pos, new_cpu)) return false;

  RtcState new_rtc{};
  NandState new_nand{};
  if (!read_pod(data, len, pos, new_rtc) || !read_pod(data, len, pos, new_nand)) return false;

  uint8_t p12_st = 0, p12_dirty = 0;
  uint32_t p12_wc = 0;
  if (!read_pod(data, len, pos, p12_st) || !read_pod(data, len, pos, p12_dirty) ||
      !read_pod(data, len, pos, p12_wc)) return false;

  uint8_t km[8]{};
  uint16_t gbuf[4]{}, gdir[4]{}, gatt[4]{}, glatch[2]{};
  uint8_t gwake[2]{};
  if (!read_bytes(data, len, pos, km, sizeof(km)) ||
      !read_bytes(data, len, pos, gbuf, sizeof(gbuf)) ||
      !read_bytes(data, len, pos, gdir, sizeof(gdir)) ||
      !read_bytes(data, len, pos, gatt, sizeof(gatt)) ||
      !read_bytes(data, len, pos, glatch, sizeof(glatch)) ||
      !read_bytes(data, len, pos, gwake, sizeof(gwake))) return false;

  uint64_t tb_acc = 0;
  uint16_t tb_ctrl = 0, bsw = 0, sb_val = 0;
  uint8_t kip = 0, ib = 0, bsr = 0, po = 0, sdp = 0, rr = 0, hr = 0;
  uint16_t sbw[BATTERY_SETTINGS_WORDS]{};
  if (!read_pod(data, len, pos, tb_acc) || !read_pod(data, len, pos, tb_ctrl) ||
      !read_pod(data, len, pos, bsw) || !read_pod(data, len, pos, kip) ||
      !read_pod(data, len, pos, ib) || !read_pod(data, len, pos, bsr) ||
      !read_pod(data, len, pos, po) || !read_pod(data, len, pos, sdp) ||
      !read_pod(data, len, pos, rr) || !read_pod(data, len, pos, hr) ||
      !read_pod(data, len, pos, sb_val) ||
      !read_bytes(data, len, pos, sbw, sizeof(sbw))) return false;

  AudioState new_aud{};
  new_aud.reset();
  if (!read_bytes(data, len, pos, new_aud.fifo, sizeof(new_aud.fifo)) ||
      !read_bytes(data, len, pos, new_aud.fifo_read_idx, sizeof(new_aud.fifo_read_idx)) ||
      !read_bytes(data, len, pos, new_aud.fifo_write_idx, sizeof(new_aud.fifo_write_idx)) ||
      !read_bytes(data, len, pos, new_aud.fifo_count, sizeof(new_aud.fifo_count)) ||
      !read_pod(data, len, pos, new_aud.timer_a_acc) ||
      !read_pod(data, len, pos, new_aud.timer_b_acc) ||
      !read_pod(data, len, pos, new_aud.sample_acc) ||
      !read_bytes(data, len, pos, new_aud.ch_ctrl, sizeof(new_aud.ch_ctrl)) ||
      !read_bytes(data, len, pos, new_aud.ch_fifo_ctrl, sizeof(new_aud.ch_fifo_ctrl)) ||
      !read_bytes(data, len, pos, new_aud.ch_dac, sizeof(new_aud.ch_dac)) ||
      !read_pod(data, len, pos, new_aud.timer_a_ctrl) ||
      !read_pod(data, len, pos, new_aud.timer_a_preload) ||
      !read_pod(data, len, pos, new_aud.timer_b_ctrl) ||
      !read_pod(data, len, pos, new_aud.timer_b_preload) ||
      !read_pod(data, len, pos, new_aud.global_ctrl) ||
      !read_pod(data, len, pos, new_aud.beeper_level)) return false;

  UartState new_uart{};
  new_uart.reset();
  if (!read_pod(data, len, pos, new_uart.rx_period) ||
      !read_pod(data, len, pos, new_uart.rx_timer) ||
      !read_pod(data, len, pos, new_uart.tx_timer) ||
      !read_bytes(data, len, pos, new_uart.regs, sizeof(new_uart.regs)) ||
      !read_pod(data, len, pos, new_uart.tx_busy) ||
      !read_pod(data, len, pos, new_uart.tx_byte)) return false;

  std::vector<uint16_t> new_int_ram(INT_RAM_WORDS);
  std::vector<uint16_t> new_ext_ram(EXT_RAM_WORDS);
  std::vector<uint16_t> new_io_regs(IO_REG_WORDS);
  if (!read_bytes(data, len, pos, new_int_ram.data(), new_int_ram.size() * sizeof(uint16_t)) ||
      !read_bytes(data, len, pos, new_ext_ram.data(), new_ext_ram.size() * sizeof(uint16_t)) ||
      !read_bytes(data, len, pos, new_io_regs.data(), new_io_regs.size() * sizeof(uint16_t))) {
    if (err_out) *err_out = "truncated TC800 RAM/IO state";
    return false;
  }

  // Commit atomically
  total_cycles_ = tot_cyc;
  status_ = static_cast<MachineStatus>(st);
  cpu_ = new_cpu;
  hw_.rtc = new_rtc;
  hw_.nand_ctrl = new_nand;
  hw_.page12_flash_state = p12_st;
  hw_.page12_dirty = p12_dirty;
  hw_.page12_write_count = p12_wc;
  std::memcpy(hw_.key_matrix, km, sizeof(km));
  std::memcpy(hw_.gpio_buf, gbuf, sizeof(gbuf));
  std::memcpy(hw_.gpio_dir, gdir, sizeof(gdir));
  std::memcpy(hw_.gpio_attrib, gatt, sizeof(gatt));
  std::memcpy(hw_.gpio_latch, glatch, sizeof(glatch));
  std::memcpy(hw_.gpio_wake_armed, gwake, sizeof(gwake));
  hw_.timebase_acc = tb_acc;
  hw_.timebase_ctrl = tb_ctrl;
  hw_.bswap_input = bsw;
  hw_.key_irq_pending = kip;
  hw_.initial_boot = ib;
  hw_.battery_settings_ready = bsr;
  hw_.powered_off = po;
  hw_.sync_datetime_pending = sdp;
  hw_.reset_requested = rr;
  hw_.halt_requested = hr;
  hw_.staged_battery_valid = sb_val;
  std::memcpy(hw_.staged_battery_words, sbw, sizeof(sbw));
  hw_.audio = std::move(new_aud);
  hw_.uart = std::move(new_uart);
  hw_.int_ram = std::move(new_int_ram);
  hw_.ext_ram = std::move(new_ext_ram);
  hw_.io_regs = std::move(new_io_regs);
  hw_.render_lcd();
  last_error_.clear();
  return true;
}

} // namespace tc800
