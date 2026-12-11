#include "spce061a.h"
#include "spce061a_core.h"

#include "comm.h"
#include "nand.h"
#include "nor.h"
#include "sound.h"
#include "state.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

extern nc2k_states_t nc2k_states;

namespace {

constexpr uint64_t kCoproClockHz = 10240000ULL;

inline uint16_t read_u16_le(const uint8_t* p, size_t off) {
    return static_cast<uint16_t>(p[off] | (static_cast<uint16_t>(p[off + 1]) << 8));
}

// Lightweight GFFS reader matching wqxweb's GffsReader to extract /sysdir/升级061.bin.
class GffsReader {
public:
    GffsReader(const uint8_t* nor, size_t nor_len, const uint8_t* nand, size_t nand_len)
        : nor_(nor), nor_len_(nor_len), nand_(nand), nand_len_(nand_len) {
        read_records();
    }

    std::vector<uint8_t> open_path(const std::vector<std::vector<uint8_t>>& parts) {
        auto it = records_.find(0);
        if (it == records_.end()) return {};
        const uint8_t* cur = it->second;
        for (const auto& part : parts) {
            if (!cur) return {};
            int id = lookup_in_dir(cur, part);
            if (id < 0) return {};
            auto next = records_.find(static_cast<uint16_t>(id));
            if (next == records_.end()) return {};
            cur = next->second;
        }
        return cur ? read_file(cur) : std::vector<uint8_t>{};
    }

private:
    static size_t sector_offset(size_t idx) {
        return 31u * 32768u + (idx < 8u ? (16384u + idx * 2048u) : ((idx - 8u) * 2048u));
    }

    void read_records() {
        for (size_t s = 0; s < 16; ++s) {
            size_t off = sector_offset(s);
            if (off + 2048u > nor_len_) return;
            if (nor_[off + 30] == 0xAA && nor_[off + 31] == 0xAA) {
                ++s;
                continue;
            }
            for (size_t i = 0; i < 64; ++i) {
                size_t rec = off + i * 32u;
                if (nor_[rec + 30] == 0xAA && nor_[rec + 31] == 0xAA) break;
                uint16_t id = read_u16_le(nor_, rec);
                if (id != 0xFFFFu && (nor_[rec + 4] & 0xE0u) == 0xC0u) {
                    records_[id] = nor_ + rec;
                }
            }
        }
    }

    int physical_block(int logical) const {
        if (logical < 0) return -1;
        if (logical < 2) return logical;
        size_t off = 30u * 32768u + 4096u + 2u * static_cast<size_t>(logical);
        if (off + 2u > nor_len_) return -1;
        uint16_t v = read_u16_le(nor_, off);
        return (v == 0xFFFFu) ? -1 : static_cast<int>(v);
    }

    bool read_block(int logical, std::vector<uint8_t>& out) const {
        int phys = physical_block(logical);
        if (phys < 0) return false;
        out.resize(16384);
        for (size_t page = 0; page < 32; ++page) {
            size_t off = (static_cast<size_t>(phys) * 32u + page) * 528u;
            if (off + 512u > nand_len_) return false;
            std::memcpy(out.data() + page * 512u, nand_ + off, 512u);
        }
        return true;
    }

    int file_block(const uint8_t* rec, size_t index) const {
        if (index < 3) return read_u16_le(rec, 18u + 2u * index);
        size_t s = index - 3u;
        size_t o = s >> 8;
        if (o >= 64) return -1;
        std::vector<uint8_t> blk;
        if (!read_block(read_u16_le(rec, o < 32 ? 24u : 26u), blk)) return -1;
        return read_u16_le(blk.data(), (o & 31u) * 512u + 2u * (s & 255u));
    }

    std::vector<uint8_t> read_file(const uint8_t* rec) const {
        size_t hi = read_u16_le(rec, 14);
        size_t lo = read_u16_le(rec, 16);
        size_t total = hi * 16384u + lo;
        if (total == 0 || total > 64u * 1024u * 1024u) return {};
        std::vector<uint8_t> out(total);
        size_t count = hi + (lo ? 1u : 0u);
        std::vector<uint8_t> blk;
        for (size_t i = 0; i < count; ++i) {
            int fb = file_block(rec, i);
            if (fb < 0 || !read_block(fb, blk)) return {};
            size_t chunk = std::min<size_t>(16384u, total - i * 16384u);
            std::memcpy(out.data() + i * 16384u, blk.data(), chunk);
        }
        return out;
    }

    int lookup_in_dir(const uint8_t* dir_rec, const std::vector<uint8_t>& name_bytes) const {
        std::vector<uint8_t> blk;
        if (!read_block(read_u16_le(dir_rec, 18), blk)) return -1;
        for (size_t i = 1; i < 1024; ++i) {
            size_t off = i * 16u;
            uint16_t id = read_u16_le(blk.data(), off);
            if (id == 0xFFFFu) break;
            bool match = true;
            for (size_t c = 0; c < 14; ++c) {
                uint8_t b = blk[off + 2u + c];
                uint8_t target = (c < name_bytes.size()) ? name_bytes[c] : 0u;
                if (c >= name_bytes.size() && (b == 0u || b == 0xFFu)) break;
                if (b != target) {
                    match = false;
                    break;
                }
            }
            if (match) return static_cast<int>(id);
        }
        return -1;
    }

    const uint8_t* nor_;
    size_t nor_len_;
    const uint8_t* nand_;
    size_t nand_len_;
    std::unordered_map<uint16_t, const uint8_t*> records_;
};

std::vector<uint8_t> extract_copro_program() {
    const uint8_t* nand_data = nand_get_raw_data();
    size_t nand_size = nand_get_raw_size();
    if (!nand_data || nand_size == 0) return {};

    const std::vector<std::vector<uint8_t>> target_path = {
        {'s', 'y', 's', 'd', 'i', 'r'},
        {0xC9, 0xFD, 0xBC, 0xB6, '0', '6', '1', '.', 'b', 'i', 'n'}, // "升级061.bin" in GBK
    };

    // 1. Try current nor_buff directly (logical 32KB bank layout).
    {
        GffsReader reader(nor_buff, NOR_SIZE, nand_data, nand_size);
        auto prog = reader.open_path(target_path);
        if (!prog.empty()) return prog;
    }

    // 2. Fallback: try with 16KB halves swapped in each 32KB NOR bank.
    std::vector<uint8_t> swapped(NOR_SIZE);
    for (size_t bank = 0; bank + 32768u <= NOR_SIZE; bank += 32768u) {
        std::memcpy(swapped.data() + bank, nor_buff + bank + 16384u, 16384u);
        std::memcpy(swapped.data() + bank + 16384u, nor_buff + bank, 16384u);
    }
    {
        GffsReader reader(swapped.data(), swapped.size(), nand_data, nand_size);
        auto prog = reader.open_path(target_path);
        if (!prog.empty()) return prog;
    }

    return {};
}

class Spce061aBridge {
public:
    void shutdown() {
        if (core_) {
            spce061a_core_destroy(core_);
            core_ = nullptr;
        }
        attached_ = false;
        rom_.clear();
        clear_runtime_state();
    }

    void init() {
        shutdown();
        if (!(nc3000mode || tc1000mode)) return;

        rom_ = extract_copro_program();
        if (rom_.empty()) {
            std::printf("[SPCE061A] /sysdir/升级061.bin not found in NAND; speech coprocessor disabled.\n");
            return;
        }

        spce061a_callbacks_t cb{};
        cb.on_dac_sample = &Spce061aBridge::s_on_dac_sample;
        cb.on_dac_enable = &Spce061aBridge::s_on_dac_enable;
        cb.on_uart_tx = &Spce061aBridge::s_on_uart_tx;

        core_ = spce061a_core_create(&cb, this);
        if (!core_) return;

        attach_core();
    }

    void reset() {
        if (!core_ || rom_.empty()) return;
        clear_runtime_state();
        attach_core();
    }

    bool is_attached() const { return attached_; }

    void step(uint64_t host_cycles) {
        if (!attached_ || !core_) return;
        uint32_t target = host_to_copro(host_cycles);
        spce061a_core_step(core_, target);
        advance_audio_to(target);
        flush_audio_buf();
    }

    void update_pins() {
        if (!attached_ || !core_) return;
        uint32_t now = host_to_copro(nc2k_states.cycles);
        spce061a_core_set_pins(core_, read_host_pins(), now);
        advance_audio_to(now);
        flush_audio_buf();
    }

    bool uart_is_active() const {
        if (!attached_) return false;
        if (!(nc3000mode || tc1000mode)) return false;
        if (nc2k_states.IRCR & 0x01u) return false;
        if (nc2k_states.ram_io[0x18] & 0x08u) return false;
        return true;
    }

    bool uart_can_read() const { return rx_count_ > 0; }

    uint8_t uart_read() {
        if (rx_count_ == 0) return 0xFFu;
        uint8_t b = rx_buf_[rx_head_];
        rx_head_ = (rx_head_ + 1u) & 15u;
        --rx_count_;
        return b;
    }

    void uart_write(uint8_t byte) {
        if (!attached_ || !core_) return;
        uint32_t now = host_to_copro(nc2k_states.cycles);
        spce061a_core_uart_rx(core_, byte, now);
    }

    void uart_clear_rx() {
        rx_head_ = 0;
        rx_count_ = 0;
    }

private:
    static uint32_t host_to_copro(uint64_t host_cycles) {
        uint64_t hz = (CYCLES_SECOND > 0) ? static_cast<uint64_t>(CYCLES_SECOND) : kCoproClockHz;
        uint64_t c = (host_cycles / hz) * kCoproClockHz + (host_cycles % hz) * kCoproClockHz / hz;
        return static_cast<uint32_t>(c);
    }

    static uint8_t read_host_pins() {
        uint8_t p = (nc2k_states.ram_io[0x0E] >> 3) & 1u;
        if (nc2k_states.ram_io[0x16] & 0x80u) p |= 2u;
        if (nc2k_states.ram_io[0x17] & 0x80u) p |= 4u;
        return p;
    }

    void clear_runtime_state() {
        rx_head_ = 0;
        rx_count_ = 0;
        dac_sample_ = 0;
        dac_enabled_ = false;
        audio_cyc_ = 0;
        audio_cyc_init_ = false;
        sample_acc_ = 0.0;
        sample_sum_ = 0.0;
        silent_tail_ = 0;
        out_count_ = 0;
    }

    void attach_core() {
        uint32_t now = host_to_copro(nc2k_states.cycles);
        uint8_t pins = read_host_pins();
        int rc = spce061a_core_attach(core_, rom_.data(), rom_.size(), now, pins, 0);
        if (rc == -2) {
            std::printf("[SPCE061A] CRC mismatch on /sysdir/升级061.bin (%zu bytes), attaching with force=1\n",
                        rom_.size());
            rc = spce061a_core_attach(core_, rom_.data(), rom_.size(), now, pins, 1);
        }
        attached_ = (rc == 0);
        audio_cyc_ = now;
        audio_cyc_init_ = true;
        if (attached_) {
            std::printf("[SPCE061A] attached /sysdir/升级061.bin (%zu bytes)\n", rom_.size());
        } else {
            std::printf("[SPCE061A] failed to attach /sysdir/升级061.bin (rc=%d)\n", rc);
        }
    }

    static void s_on_dac_sample(void* ud, uint16_t raw_dac, int enabled, uint32_t cyc) {
        static_cast<Spce061aBridge*>(ud)->on_dac_sample(raw_dac, enabled != 0, cyc);
    }

    static void s_on_dac_enable(void* ud, int enabled, uint32_t cyc) {
        static_cast<Spce061aBridge*>(ud)->on_dac_enable(enabled != 0, cyc);
    }

    static void s_on_uart_tx(void* ud, uint8_t byte, uint32_t cyc) {
        static_cast<Spce061aBridge*>(ud)->on_uart_tx(byte, cyc);
    }

    void on_dac_sample(uint16_t raw_dac, bool enabled, uint32_t cyc) {
        advance_audio_to(cyc);
        int16_t signed_val = static_cast<int16_t>(raw_dac ^ 0x8000u);
        dac_sample_ = enabled ? static_cast<int16_t>(signed_val / 2) : 0;
    }

    void on_dac_enable(bool enabled, uint32_t cyc) {
        advance_audio_to(cyc);
        dac_enabled_ = enabled;
    }

    void on_uart_tx(uint8_t byte, uint32_t /*cyc*/) {
        if ((nc2k_states.TMR & 0x20u) == 0) return;
        if (rx_count_ >= 16u) return;
        uint8_t slot = static_cast<uint8_t>((rx_head_ + rx_count_) & 15u);
        rx_buf_[slot] = byte;
        ++rx_count_;
    }

    void advance_audio_to(uint32_t target_cyc) {
        if (!audio_cyc_init_) {
            audio_cyc_ = target_cyc;
            audio_cyc_init_ = true;
            return;
        }
        int32_t diff = static_cast<int32_t>(target_cyc - audio_cyc_);
        if (diff <= 0) return;
        audio_cyc_ = target_cyc;

        int16_t level = dac_enabled_ ? dac_sample_ : 0;
        // Fast-path skip when completely silent and tail already flushed.
        if (level == 0 && silent_tail_ == 0 && sample_sum_ == 0.0) {
            return;
        }
        if (level != 0) {
            silent_tail_ = 256; // ~6 ms tail after speech stops
        }

        const double cycles_per_sample = static_cast<double>(kCoproClockHz) / static_cast<double>(BEEPER_AUDIO_HZ);
        double remaining = static_cast<double>(diff);
        while (remaining > 0.0) {
            double need = cycles_per_sample - sample_acc_;
            if (remaining < need) {
                sample_sum_ += static_cast<double>(level) * remaining;
                sample_acc_ += remaining;
                remaining = 0.0;
            } else {
                sample_sum_ += static_cast<double>(level) * need;
                remaining -= need;
                double avg = sample_sum_ / cycles_per_sample;
                int32_t iv = static_cast<int32_t>(avg);
                if (iv > 32767) iv = 32767;
                if (iv < -32768) iv = -32768;
                push_sample(static_cast<int16_t>(iv));
                sample_acc_ = 0.0;
                sample_sum_ = 0.0;
                if (level == 0 && silent_tail_ > 0) {
                    --silent_tail_;
                    if (silent_tail_ == 0) break;
                }
            }
        }
    }

    void push_sample(int16_t s) {
        out_buf_[out_count_++] = s;
        if (out_count_ >= kOutBufCap) {
            flush_audio_buf();
        }
    }

    void flush_audio_buf() {
        if (out_count_ > 0) {
            sound_push_spce061a_samples(out_buf_, out_count_);
            out_count_ = 0;
        }
    }

    spce061a_core_t* core_ = nullptr;
    bool attached_ = false;
    std::vector<uint8_t> rom_;

    uint8_t rx_buf_[16]{};
    uint8_t rx_head_ = 0;
    uint8_t rx_count_ = 0;

    int16_t dac_sample_ = 0;
    bool dac_enabled_ = false;
    uint32_t audio_cyc_ = 0;
    bool audio_cyc_init_ = false;
    double sample_acc_ = 0.0;
    double sample_sum_ = 0.0;
    int silent_tail_ = 0;

    static constexpr int kOutBufCap = 512;
    int16_t out_buf_[kOutBufCap]{};
    int out_count_ = 0;
};

Spce061aBridge g_spce;

} // namespace

void spce061a_init() { g_spce.init(); }
void spce061a_shutdown() { g_spce.shutdown(); }
void spce061a_reset() { g_spce.reset(); }
bool spce061a_is_attached() { return g_spce.is_attached(); }
void spce061a_step(uint64_t host_cycles) { g_spce.step(host_cycles); }
void spce061a_update_pins() { g_spce.update_pins(); }
bool spce061a_uart_is_active() { return g_spce.uart_is_active(); }
bool spce061a_uart_can_read() { return g_spce.uart_can_read(); }
uint8_t spce061a_uart_read() { return g_spce.uart_read(); }
void spce061a_uart_write(uint8_t byte) { g_spce.uart_write(byte); }
void spce061a_uart_clear_rx() { g_spce.uart_clear_rx(); }
