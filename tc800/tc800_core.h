#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace tc800 {

static constexpr uint64_t CPU_CLOCK_HZ = 51609600ULL;
static constexpr uint32_t AUDIO_SAMPLE_RATE = 48000;
static constexpr uint32_t AUDIO_CHANNELS = 2;
static constexpr size_t AUDIO_QUEUE_MAX_SAMPLES = 96000; // 1s stereo i16

static constexpr uint32_t LCD_WIDTH = 160;
static constexpr uint32_t LCD_HEIGHT = 80;
static constexpr size_t LCD_RGBA_SIZE = LCD_WIDTH * LCD_HEIGHT * 4;

static constexpr size_t NOR_BYTE_SIZE = 2490368;      // 1,245,184 u16 words
static constexpr size_t NOR_WORD_SIZE = 1245184;
static constexpr size_t NAND_BYTE_SIZE = 34603008;    // 65,536 * 528 bytes
static constexpr size_t PAGE12_BYTE_SIZE = 131072;    // 65,536 u16 words
static constexpr size_t PAGE12_WORD_SIZE = 65536;
static constexpr size_t INT_RAM_WORDS = 8192;         // 0x0000..0x1FFF
static constexpr size_t EXT_RAM_WORDS = 131072;       // 0x130000..0x14FFFF
static constexpr size_t IO_REG_WORDS = 4096;          // 0x7000..0x7FFF
static constexpr size_t BATTERY_SETTINGS_WORDS = 13;  // RAM[3068..3080] = 26 bytes

enum class MachineStatus : uint8_t {
  Running = 0,
  Halted = 1,
  PoweredOff = 2,
  Faulted = 4,
};

struct CpuState {
  uint8_t irq_lines[8]{};
  uint16_t regs[8]{};      // 0:SP, 1:R1, 2:R2, 3:R3, 4:R4, 5:BP, 6:SR, 7:PC
  uint16_t alt_regs[4]{};  // alternate R1..R4 bank
  uint64_t inst_count = 0;

  uint8_t irq_enable = 0;
  uint8_t fiq_enable = 0;
  uint8_t nested_irq = 0;
  uint8_t in_irq = 0;
  uint8_t in_fiq = 0;
  uint8_t sb = 0;          // secondary register bank flag (FR bit 13)
  uint8_t aq = 0;          // division sign flag (FR bit 14)
  uint8_t fra = 0;         // fractional multiply mode (FR bit 12)
  uint8_t fir_mov = 1;     // FIR delay line shift enable (FR bit 11)
  uint8_t halted = 0;
  uint8_t sec_bank = 0;    // shift buffer bank (0 or 1)
  uint8_t pri = 8;         // IRQ priority threshold (0..8)
  uint8_t sb_ext[2]{};     // 4-bit shift buffer / MR extension per bank

  void reset(uint16_t reset_vector);
  uint32_t pc22() const { return (static_cast<uint32_t>(regs[6] & 0x3Fu) << 16) | regs[7]; }
  void set_pc22(uint32_t addr) {
    regs[7] = static_cast<uint16_t>(addr & 0xFFFFu);
    regs[6] = static_cast<uint16_t>((regs[6] & 0xFFC0u) | ((addr >> 16) & 0x3Fu));
  }
  uint16_t ds() const { return static_cast<uint16_t>((regs[6] >> 10) & 0x3Fu); }
  void set_ds(uint16_t val) {
    regs[6] = static_cast<uint16_t>((regs[6] & 0x03FFu) | ((val & 0x3Fu) << 10));
  }
  uint16_t read_fr() const;
  void write_fr(uint16_t val);
  void set_sb(uint8_t new_sb);
};

struct AudioState {
  std::deque<int16_t> pcm_queue;
  uint16_t fifo[2][8]{};
  uint32_t fifo_read_idx[2]{};
  uint32_t fifo_write_idx[2]{};
  uint32_t fifo_count[2]{};

  uint64_t timer_a_acc = 0;
  uint64_t timer_b_acc = 0;
  uint64_t sample_acc = 0;

  uint16_t ch_ctrl[2]{};
  uint16_t ch_fifo_ctrl[2]{};
  uint16_t ch_dac[2]{0x8000, 0x8000};
  uint16_t timer_a_ctrl = 0;
  uint16_t timer_a_preload = 0;
  uint16_t timer_b_ctrl = 0;
  uint16_t timer_b_preload = 0;
  uint16_t global_ctrl = 0x4000;
  uint8_t beeper_level = 0;

  void reset();
  uint16_t read(uint16_t io_offset) const;
  void write(uint16_t io_offset, uint16_t val);
  void advance(uint64_t cycles);
};

struct UartState {
  std::deque<uint8_t> rx_fifo;
  std::deque<uint8_t> rx_pending;
  std::deque<uint8_t> tx_fifo;
  uint64_t rx_period = 0;
  uint64_t rx_timer = 0;
  uint64_t tx_timer = 0;
  uint16_t regs[10]{};
  uint8_t tx_busy = 0;
  uint8_t tx_byte = 0;

  void reset();
  void refresh_status();
  uint16_t read(uint16_t reg_idx);
  void write(uint16_t reg_idx, uint16_t val);
  void advance(uint64_t cycles);
};

struct RtcState {
  uint64_t sec_acc = 0;
  uint64_t timer_acc = 0;
  uint16_t sec = 0;
  uint16_t min = 0;
  uint16_t hour = 0;
  uint16_t alarm_sec = 0;
  uint16_t alarm_min = 0;
  uint16_t alarm_hour = 0;
  uint16_t ctrl = 0x8000;
  uint16_t status = 0;
  uint16_t enable = 0;
  uint8_t half_sec = 0;

  void reset();
  uint16_t read(uint16_t io_offset) const;
  void write(uint16_t io_offset, uint16_t val);
  void advance(uint64_t cycles);
};

struct NandState {
  uint16_t ctrl = 0;
  uint16_t cmd_reg = 0;
  uint16_t addr_reg = 0;
  uint16_t write_reg = 0;
  uint16_t read_trig = 0;
  uint8_t page_buf[528]{};
  uint32_t page_addr = 0;
  uint32_t write_count = 0;
  uint16_t col_addr = 0;
  uint16_t read_latch = 0xFFFF;
  uint8_t dirty_page = 0;
  uint8_t op_error = 0;
  uint8_t nand_dirty = 0;
  uint8_t state = 0;
  uint8_t addr_phase = 0;
  uint8_t status_byte = 0x40;

  void reset_controller();
  void address_byte(uint8_t byte);
  uint8_t read_byte(const std::vector<uint8_t>& nand_data);
};

struct DateTimeFields {
  uint16_t year_since_1900 = 126; // 2026
  uint16_t month_0based = 0;      // 0..11
  uint16_t day_1based = 1;        // 1..31
  uint16_t hour = 0;              // 0..23
  uint16_t minute = 0;            // 0..59
  uint16_t second = 0;            // 0..59
};

struct HardwareState {
  AudioState audio;
  UartState uart;
  RtcState rtc;
  NandState nand_ctrl;

  std::vector<uint16_t> nor;      // 1,245,184 words
  std::vector<uint8_t> nand;      // 34,603,008 bytes
  std::vector<uint16_t> page12;   // 65,536 words
  std::vector<uint16_t> int_ram;  // 8,192 words
  std::vector<uint16_t> ext_ram;  // 131,072 words
  std::vector<uint16_t> io_regs;  // 4,096 words

  uint8_t page12_flash_state = 0;
  uint8_t page12_dirty = 0;
  uint32_t page12_write_count = 0;

  // GPIO A..D (4 ports)
  uint8_t key_matrix[8]{};
  uint16_t gpio_buf[4]{};
  uint16_t gpio_dir[4]{};
  uint16_t gpio_attrib[4]{};
  uint16_t gpio_latch[2]{};
  uint8_t gpio_wake_armed[2]{};

  uint64_t timebase_acc = 0;
  uint16_t timebase_ctrl = 0;
  uint16_t bswap_input = 0;
  uint8_t key_irq_pending = 0;

  uint8_t initial_boot = 1;
  uint8_t battery_settings_ready = 0;
  uint8_t powered_off = 0;
  uint8_t sync_datetime_pending = 1;
  uint8_t reset_requested = 0;
  uint8_t halt_requested = 0;

  uint16_t staged_battery_valid = 0;
  uint16_t staged_battery_words[BATTERY_SETTINGS_WORDS]{};

  // LCD output buffers
  std::vector<uint8_t> lcd_rgba;  // 160 * 80 * 4
  uint8_t aux_lcd[LCD_HEIGHT]{};

  // Optional deterministic host time callback (if null, uses system local time)
  DateTimeFields (*datetime_provider)() = nullptr;

  void init_buffers();
  void reset_peripherals_for_reboot();
  uint16_t read_word(uint32_t addr);
  void write_word(uint32_t addr, uint16_t val);
  void nand_read_dma();
  void nand_write_dma();
  void advance_cycles(uint64_t cycles);
  void render_lcd();
  void set_keys_down(const uint8_t* tags, size_t len);
  void set_key_matrix_raw(const uint8_t matrix[8]);
  uint8_t compute_keypad_scan_cols() const;
  uint16_t read_gpio_input(uint32_t port) const;
  void update_beeper_from_port_b();
  void sync_datetime_now();
  bool is_grayscale_mode() const {
    return io_regs.size() > 0x189 && (io_regs[0x189] & 4u) != 0;
  }
};

// Map an iLava key tag (ASCII/control/128..135) to TC800 8x8 matrix (row 0..7, col 0..7).
bool ilava_tag_to_matrix(uint8_t tag, uint8_t& out_row, uint8_t& out_col);

class Tc800Machine {
 public:
  Tc800Machine() = default;

  bool init(const uint8_t* nor_bytes, size_t nor_len,
            const uint8_t* nand_bytes, size_t nand_len,
            const uint8_t* page12_bytes, size_t page12_len,
            std::string* err_out = nullptr);

  void reset();
  void power_off();
  void sync_host_datetime();
  uint64_t run_cycles(uint64_t max_cycles);
  void set_keys_down(const uint8_t* tags, size_t len);
  void set_key_matrix_raw(const uint8_t matrix[8]);

  size_t drain_audio_interleaved(int16_t* dst, size_t max_frames);

  const uint8_t* frame_rgba() const { return hw_.lcd_rgba.data(); }
  const uint8_t* auxiliary_lcd() const { return hw_.aux_lcd; }
  bool is_grayscale_mode() const { return hw_.is_grayscale_mode(); }
  bool is_powered_off() const { return hw_.powered_off != 0; }
  bool battery_settings_ready() const { return hw_.battery_settings_ready != 0; }
  MachineStatus status() const { return status_; }
  const std::string& last_error() const { return last_error_; }
  uint64_t total_cycles() const { return total_cycles_; }

  const std::vector<uint8_t>& nand_bytes() const { return hw_.nand; }
  std::vector<uint8_t> export_page12_bytes() const;

  bool save_state(std::vector<uint8_t>& out) const;
  bool load_state(const uint8_t* data, size_t len, std::string* err_out = nullptr);

  HardwareState& hardware() { return hw_; }
  const HardwareState& hardware() const { return hw_; }
  CpuState& cpu() { return cpu_; }
  const CpuState& cpu() const { return cpu_; }

 private:
  void apply_reset_if_requested();
  void update_irq_lines();
  bool step_cpu(uint32_t& out_cycles, std::string& out_fault);
  bool alu_op(uint8_t op, uint16_t a, uint16_t b, bool update_flags,
              bool& has_result, uint16_t& result, std::string& out_fault);
  uint32_t execute_branch(uint16_t ins);
  bool execute_muls(uint16_t ins, uint32_t pc_before, bool is_signed, bool ext_len,
                    uint32_t& out_cycles, std::string& out_fault);
  void enter_irq(uint8_t irq_num);
  void software_break();
  void call_register();
  uint16_t fetch_extension();
  void divs_step();
  void divq_step();

  HardwareState hw_;
  CpuState cpu_;
  uint64_t nor_fingerprint_ = 0;
  uint64_t total_cycles_ = 0;
  MachineStatus status_ = MachineStatus::Running;
  std::string last_error_;
};

} // namespace tc800
