#include "tc800_bridge.h"
#include "tc800_core.h"

#include "cmd.h"
#include "comm.h"
#include "sound.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

extern WqxRom nc2k_rom;

namespace {

tc800::Tc800Machine g_tc800;
bool g_tc800_initialized = false;
uint8_t g_tc800_key_matrix[8]{};
double g_tc800_cycle_rem = 0.0;

bool read_all_bytes(const std::string& path, std::vector<uint8_t>& out) {
  FILE* fp = std::fopen(path.c_str(), "rb");
  if (!fp) return false;
  std::fseek(fp, 0, SEEK_END);
  long sz = std::ftell(fp);
  std::fseek(fp, 0, SEEK_SET);
  if (sz < 0) {
    std::fclose(fp);
    return false;
  }
  out.resize(static_cast<size_t>(sz));
  if (sz > 0) {
    size_t n = std::fread(out.data(), 1, static_cast<size_t>(sz), fp);
    out.resize(n);
  }
  std::fclose(fp);
  return true;
}

bool write_all_bytes(const std::string& path, const uint8_t* data, size_t len) {
  FILE* fp = std::fopen(path.c_str(), "wb");
  if (!fp) {
    std::printf("[tc800] failed to open %s for writing\n", path.c_str());
    return false;
  }
  if (len > 0) {
    std::fwrite(data, 1, len, fp);
  }
  std::fflush(fp);
  std::fclose(fp);
  return true;
}

} // namespace

void tc800_clear_keys() {
  std::memset(g_tc800_key_matrix, 0, sizeof(g_tc800_key_matrix));
  if (g_tc800_initialized) {
    g_tc800.set_key_matrix_raw(g_tc800_key_matrix);
  }
}

void tc800_load_rom() {
  g_tc800_initialized = false;
  g_tc800_cycle_rem = 0.0;
  std::memset(g_tc800_key_matrix, 0, sizeof(g_tc800_key_matrix));

  std::vector<uint8_t> nor_bytes;
  std::vector<uint8_t> nand_bytes;
  std::vector<uint8_t> page12_bytes;

  if (!read_all_bytes(nc2k_rom.norFlashPath, nor_bytes)) {
    std::printf("[tc800] failed to read NOR file: %s\n", nc2k_rom.norFlashPath.c_str());
    return;
  }
  if (!read_all_bytes(nc2k_rom.nandFlashPath, nand_bytes)) {
    std::printf("[tc800] failed to read NAND file: %s\n", nc2k_rom.nandFlashPath.c_str());
    return;
  }
  if (!read_all_bytes(nc2k_rom.page12Path, page12_bytes)) {
    std::printf("[tc800] page12 file not found (%s), initializing blank 128KB page12\n",
                nc2k_rom.page12Path.c_str());
    page12_bytes.assign(tc800::PAGE12_BYTE_SIZE, 0xFFu);
  }

  std::string err;
  if (!g_tc800.init(nor_bytes.data(), nor_bytes.size(),
                    nand_bytes.data(), nand_bytes.size(),
                    page12_bytes.data(), page12_bytes.size(), &err)) {
    std::printf("[tc800] init failed: %s\n", err.c_str());
    return;
  }

  g_tc800_initialized = true;
  std::printf("[tc800] loaded NOR=%zu, NAND=%zu, PAGE12=%zu\n",
              nor_bytes.size(), nand_bytes.size(), page12_bytes.size());

  if (enable_load_state) {
    tc800_load_state();
  }
  if (enable_auto_time_sync) {
    g_tc800.sync_host_datetime();
  }
}

void tc800_run_slice(uint32_t time_slice_ms) {
  std::string msg = get_message();
  if (!msg.empty()) {
    handle_cmd(msg);
  }
  if (reload_pending || !g_tc800_initialized) {
    return;
  }

  double mult = speed_multiplier;
  if (fast_forward) {
    mult = (fast_forward_limit == 0.0) ? 2.0 : fast_forward_limit;
  }

  double want = (static_cast<double>(time_slice_ms) * static_cast<double>(tc800::CPU_CLOCK_HZ) / 1000.0) * mult;
  g_tc800_cycle_rem += want;
  if (g_tc800_cycle_rem < 0.0) g_tc800_cycle_rem = 0.0;
  uint64_t budget = static_cast<uint64_t>(g_tc800_cycle_rem);
  if (budget == 0) return;

  // Cap single slice to avoid stalls during catch-up
  constexpr uint64_t kMaxSliceCycles = tc800::CPU_CLOCK_HZ / 10; // 100ms max
  if (budget > kMaxSliceCycles) {
    budget = kMaxSliceCycles;
    g_tc800_cycle_rem = static_cast<double>(budget);
  }

  uint64_t ran = g_tc800.run_cycles(budget);
  if (g_tc800.status() == tc800::MachineStatus::Running ||
      g_tc800.status() == tc800::MachineStatus::Halted) {
    g_tc800_cycle_rem -= static_cast<double>(ran);
    if (g_tc800_cycle_rem < 0.0) g_tc800_cycle_rem = 0.0;
  } else {
    g_tc800_cycle_rem = 0.0;
  }

  if (g_tc800.status() == tc800::MachineStatus::Faulted) {
    RATE_LIMIT_LOG(3000, 3, "[tc800] CPU faulted: %s", g_tc800.last_error().c_str());
  }

  // Drain 48kHz stereo PCM and push mono stream to SDL audio mixer
  static int16_t stereo_buf[4096 * 2];
  static int16_t mono_buf[4096];
  while (true) {
    size_t frames = g_tc800.drain_audio_interleaved(stereo_buf, 4096);
    if (frames == 0) break;
    for (size_t i = 0; i < frames; ++i) {
      mono_buf[i] = stereo_buf[i * 2];
    }
    sound_push_tc800_samples(mono_buf, static_cast<int>(frames));
    if (frames < 4096) break;
  }
}

void tc800_cold_reset() {
  if (!g_tc800_initialized) return;
  g_tc800.reset();
  if (enable_auto_time_sync) {
    g_tc800.sync_host_datetime();
  }
  std::printf("[tc800] cold reset done\n");
}

void tc800_warm_reset() {
  tc800_cold_reset();
}

void tc800_sync_time() {
  if (!g_tc800_initialized) return;
  g_tc800.sync_host_datetime();
  std::printf("[tc800] scheduled host datetime sync\n");
}

void tc800_save_flash(const std::string& file_prefix) {
  if (!g_tc800_initialized) return;
  std::string nand_path = file_prefix.empty() ? nc2k_rom.nandFlashPath : (file_prefix + ".nand");
  std::string p12_path = file_prefix.empty() ? nc2k_rom.page12Path : (file_prefix + ".page12");

  const auto& nand = g_tc800.nand_bytes();
  write_all_bytes(nand_path, nand.data(), nand.size());

  auto p12 = g_tc800.export_page12_bytes();
  write_all_bytes(p12_path, p12.data(), p12.size());

  std::printf("flash saved to file!!\n");
}

void tc800_save_state(const std::string& file_prefix) {
  if (!g_tc800_initialized) return;
  std::string path = file_prefix.empty() ? nc2k_rom.statesPath : (file_prefix + ".state");
  std::vector<uint8_t> data;
  if (!g_tc800.save_state(data)) {
    std::printf("[tc800] save_state failed\n");
    return;
  }
  if (write_all_bytes(path, data.data(), data.size())) {
    std::printf("state saved to file %s!!\n", path.c_str());
  }
}

void tc800_load_state() {
  if (!g_tc800_initialized) return;
  std::vector<uint8_t> data;
  if (!read_all_bytes(nc2k_rom.statesPath, data)) {
    std::printf("states file %s open failed, skip loading!\n", nc2k_rom.statesPath.c_str());
    return;
  }
  std::string err;
  if (g_tc800.load_state(data.data(), data.size(), &err)) {
    std::printf("loaded states from %s, ret=%zu\n", nc2k_rom.statesPath.c_str(), data.size());
  } else {
    std::printf("[tc800] load_state failed (%s): %s\n", nc2k_rom.statesPath.c_str(), err.c_str());
  }
}

void tc800_set_key_matrix(int row, int col, bool down) {
  if (row < 0 || row >= 8 || col < 0 || col >= 8) return;
  if (down) {
    g_tc800_key_matrix[row] |= static_cast<uint8_t>(1u << col);
  } else {
    g_tc800_key_matrix[row] &= static_cast<uint8_t>(~(1u << col));
  }
  if (g_tc800_initialized) {
    g_tc800.set_key_matrix_raw(g_tc800_key_matrix);
  }
}

bool tc800_is_lcd_on() {
  if (!g_tc800_initialized) return false;
  return !g_tc800.is_powered_off();
}

const uint8_t* tc800_get_frame_rgba() {
  if (!g_tc800_initialized) return nullptr;
  return g_tc800.frame_rgba();
}

const uint8_t* tc800_get_aux_lcd() {
  if (!g_tc800_initialized) return nullptr;
  return g_tc800.auxiliary_lcd();
}
