#include "tc800_core.h"

#include <cstdio>
#include <cstring>

namespace tc800 {

static inline uint32_t clz32(uint32_t x) {
  if (x == 0) return 32;
#if defined(__GNUC__) || defined(__clang__)
  return static_cast<uint32_t>(__builtin_clz(x));
#else
  uint32_t n = 0;
  while ((x & 0x80000000u) == 0) {
    x <<= 1;
    ++n;
  }
  return n;
#endif
}

void CpuState::reset(uint16_t reset_vector) {
  std::memset(irq_lines, 0, sizeof(irq_lines));
  std::memset(regs, 0, sizeof(regs));
  std::memset(alt_regs, 0, sizeof(alt_regs));
  inst_count = 0;
  irq_enable = 0;
  fiq_enable = 0;
  nested_irq = 0;
  in_irq = 0;
  in_fiq = 0;
  sb = 0;
  aq = 0;
  fra = 0;
  fir_mov = 1;
  halted = 0;
  sec_bank = 0;
  pri = 8;
  sb_ext[0] = 0;
  sb_ext[1] = 0;
  regs[7] = reset_vector;
}

void CpuState::set_sb(uint8_t new_sb) {
  new_sb &= 1u;
  if (sb != new_sb) {
    for (int i = 0; i < 4; ++i) {
      uint16_t tmp = regs[1 + i];
      regs[1 + i] = alt_regs[i];
      alt_regs[i] = tmp;
    }
    sb = new_sb;
  }
}

uint16_t CpuState::read_fr() const {
  return static_cast<uint16_t>(
      (static_cast<uint16_t>(aq & 1u) << 14) |
      (static_cast<uint16_t>(sb & 1u) << 13) |
      (static_cast<uint16_t>(fra & 1u) << 12) |
      (static_cast<uint16_t>(fir_mov & 1u) << 11) |
      (static_cast<uint16_t>(sb_ext[sec_bank & 1u] & 0x0Fu) << 7) |
      (static_cast<uint16_t>(fiq_enable & 1u) << 6) |
      (static_cast<uint16_t>(irq_enable & 1u) << 5) |
      (static_cast<uint16_t>(nested_irq & 1u) << 4) |
      static_cast<uint16_t>(pri & 0x0Fu));
}

void CpuState::write_fr(uint16_t val) {
  aq = static_cast<uint8_t>((val >> 14) & 1u);
  set_sb(static_cast<uint8_t>((val >> 13) & 1u));
  fra = static_cast<uint8_t>((val >> 12) & 1u);
  fir_mov = static_cast<uint8_t>((val >> 11) & 1u);
  sb_ext[sec_bank & 1u] = static_cast<uint8_t>((val >> 7) & 0x0Fu);
  fiq_enable = static_cast<uint8_t>((val >> 6) & 1u);
  irq_enable = static_cast<uint8_t>((val >> 5) & 1u);
  nested_irq = static_cast<uint8_t>((val >> 4) & 1u);
  pri = static_cast<uint8_t>(val & 0x0Fu);
}

uint16_t Tc800Machine::fetch_extension() {
  uint32_t addr = cpu_.pc22();
  uint16_t w = hw_.read_word(addr);
  cpu_.set_pc22(addr + 1u);
  return w;
}

void Tc800Machine::enter_irq(uint8_t irq_num) {
  uint8_t prev_bank = cpu_.sec_bank;
  cpu_.sec_bank = 1;
  cpu_.sb_ext[prev_bank & 1u] &= 0x0Fu;

  uint16_t sp = cpu_.regs[0];
  hw_.write_word(sp, cpu_.regs[7]);
  hw_.write_word(static_cast<uint16_t>(sp - 1u), cpu_.regs[6]);
  uint16_t sp2 = static_cast<uint16_t>(sp - 2u);
  cpu_.regs[0] = sp2;

  if (cpu_.nested_irq) {
    uint16_t fr = static_cast<uint16_t>(
        (static_cast<uint16_t>(cpu_.aq & 1u) << 14) |
        (static_cast<uint16_t>(cpu_.sb & 1u) << 13) |
        (static_cast<uint16_t>(cpu_.fra & 1u) << 12) |
        (static_cast<uint16_t>(cpu_.fir_mov & 1u) << 11) |
        (static_cast<uint16_t>(cpu_.sb_ext[1] & 0x0Fu) << 7) |
        (static_cast<uint16_t>(cpu_.fiq_enable & 1u) << 6) |
        (static_cast<uint16_t>(cpu_.irq_enable & 1u) << 5) |
        0x0010u |
        static_cast<uint16_t>(cpu_.pri & 0x0Fu));
    hw_.write_word(sp2, fr);
    cpu_.pri = irq_num;
    cpu_.regs[0] = static_cast<uint16_t>(sp - 3u);
  }

  cpu_.in_irq = 1;
  uint16_t vec = hw_.read_word(static_cast<uint32_t>(0xFFF8u + irq_num));
  cpu_.halted = 0;
  cpu_.regs[6] = 0;
  cpu_.regs[7] = vec;
}

void Tc800Machine::software_break() {
  uint16_t sp = cpu_.regs[0];
  hw_.write_word(sp, cpu_.regs[7]);
  hw_.write_word(static_cast<uint16_t>(sp - 1u), cpu_.regs[6]);
  cpu_.regs[0] = static_cast<uint16_t>(sp - 2u);
  uint16_t vec = 0xFFFFu;
  if (hw_.nor.size() >= 65526u) {
    vec = hw_.nor[65525u]; // byte offset 131050 = word 0xFFF5
  }
  cpu_.regs[6] = 0;
  cpu_.regs[7] = vec;
}

void Tc800Machine::call_register() {
  uint16_t sp = cpu_.regs[0];
  uint16_t sr = cpu_.regs[6];
  hw_.write_word(sp, cpu_.regs[7]);
  hw_.write_word(static_cast<uint16_t>(sp - 1u), sr);
  cpu_.regs[0] = static_cast<uint16_t>(sp - 2u);
  cpu_.regs[7] = cpu_.regs[3];
  cpu_.regs[6] = static_cast<uint16_t>((sr & 0xFFC0u) | (cpu_.regs[4] & 0x003Fu));
}

void Tc800Machine::divs_step() {
  uint16_t r2 = cpu_.regs[2];
  uint16_t addend = cpu_.aq ? static_cast<uint16_t>(0u - r2) : r2;
  uint32_t sum = static_cast<uint32_t>(addend) + static_cast<uint32_t>(cpu_.regs[4]);
  cpu_.aq = static_cast<uint8_t>((sum >> 15) & 1u);
  uint32_t r3_shl = static_cast<uint32_t>(cpu_.regs[3]) << 1;
  uint32_t qbit = (static_cast<int16_t>(sum) >= 0) ? 1u : 0u;
  cpu_.regs[3] = static_cast<uint16_t>(r3_shl | qbit);
  cpu_.regs[4] = static_cast<uint16_t>((r3_shl | (sum << 17)) >> 16);
}

void Tc800Machine::divq_step() {
  uint16_t r2 = cpu_.regs[2];
  uint16_t addend = cpu_.aq ? static_cast<uint16_t>(0u - r2) : r2;
  uint32_t sum = static_cast<uint32_t>(cpu_.regs[4]) + static_cast<uint32_t>(addend);
  cpu_.aq = static_cast<uint8_t>((sum >> 15) & 1u);
  uint32_t r3_shl = static_cast<uint32_t>(cpu_.regs[3]) << 1;
  uint32_t qbit = (static_cast<int16_t>(sum) >= 0) ? 1u : 0u;
  cpu_.regs[3] = static_cast<uint16_t>(r3_shl | qbit);
  cpu_.regs[4] = static_cast<uint16_t>((r3_shl | (sum << 17)) >> 16);
}

uint32_t Tc800Machine::execute_branch(uint16_t ins) {
  uint16_t sr = cpu_.regs[6];
  bool c = (sr & 0x0040u) != 0;
  bool s = (sr & 0x0080u) != 0;
  bool z = (sr & 0x0100u) != 0;
  bool n = (sr & 0x0200u) != 0;

  bool take = false;
  switch ((ins >> 12) & 0x0Fu) {
    case 0:  take = !c; break;
    case 1:  take = c; break;
    case 2:  take = !s; break;
    case 3:  take = s; break;
    case 4:  take = !z; break;
    case 5:  take = z; break;
    case 6:  take = !n; break;
    case 7:  take = n; break;
    case 8:  take = (!c) || z; break;
    case 9:  take = c && (!z); break;
    case 10: take = s || z; break;
    case 11: take = (!s) && (!z); break;
    case 12: take = (n == s); break;
    case 13: take = (n != s); break;
    case 14: take = true; break;
    case 15: take = false; break;
  }

  if (!take) {
    return 2u;
  }

  uint32_t disp = ins & 0x3Fu;
  uint64_t cur = cpu_.pc22();
  uint64_t next = (ins & 0x40u) ? (cur - disp) : (cur + disp);
  cpu_.set_pc22(static_cast<uint32_t>(next));
  return 4u;
}

bool Tc800Machine::alu_op(uint8_t op, uint16_t a, uint16_t b, bool update_flags,
                          bool& has_result, uint16_t& result, std::string& out_fault) {
  auto set_zn = [&](uint16_t r) {
    if (!update_flags) return;
    uint16_t sr = static_cast<uint16_t>(cpu_.regs[6] & 0xFCFFu); // clear N(512), Z(256)
    if (r & 0x8000u) sr |= 0x0200u;
    if (r == 0) sr |= 0x0100u;
    cpu_.regs[6] = sr;
  };

  auto set_nzsc = [&](uint32_t res, uint16_t lhs, uint16_t rhs) {
    if (!update_flags) return;
    uint16_t sr = static_cast<uint16_t>(cpu_.regs[6] & 0xFC3Fu); // clear N, Z, S, C
    uint32_t carry = (res >> 16) & 1u;
    uint32_t xor_sign = ((lhs ^ rhs) >> 15) & 1u;
    if (carry != xor_sign) sr |= 0x0080u; // S
    uint16_t r16 = static_cast<uint16_t>(res & 0xFFFFu);
    if (r16 & 0x8000u) sr |= 0x0200u;     // N
    else if (r16 == 0) sr |= 0x0100u;     // Z
    if (carry) sr |= 0x0040u;             // C
    cpu_.regs[6] = sr;
  };

  has_result = true;
  switch (op) {
    case 0: { // ADD
      uint32_t res = static_cast<uint32_t>(a) + static_cast<uint32_t>(b);
      set_nzsc(res, a, b);
      result = static_cast<uint16_t>(res);
      return true;
    }
    case 1: { // ADC
      uint32_t c = (cpu_.regs[6] >> 6) & 1u;
      uint32_t res = static_cast<uint32_t>(a) + static_cast<uint32_t>(b) + c;
      set_nzsc(res, a, b);
      result = static_cast<uint16_t>(res);
      return true;
    }
    case 2: // SUB
    case 4: { // CMP
      uint16_t nb = static_cast<uint16_t>(~b);
      uint32_t res = static_cast<uint32_t>(a) + static_cast<uint32_t>(nb) + 1u;
      set_nzsc(res, a, nb);
      if (op == 4) {
        has_result = false;
        result = 0;
      } else {
        result = static_cast<uint16_t>(res);
      }
      return true;
    }
    case 3: { // SBC
      uint16_t nb = static_cast<uint16_t>(~b);
      uint32_t c = (cpu_.regs[6] >> 6) & 1u;
      uint32_t res = static_cast<uint32_t>(a) + static_cast<uint32_t>(nb) + c;
      set_nzsc(res, a, nb);
      result = static_cast<uint16_t>(res);
      return true;
    }
    case 6: { // NEG
      uint16_t res = static_cast<uint16_t>(0u - b);
      set_zn(res);
      result = res;
      return true;
    }
    case 8: { // XOR
      uint16_t res = static_cast<uint16_t>(a ^ b);
      set_zn(res);
      result = res;
      return true;
    }
    case 9: { // LOAD
      set_zn(b);
      result = b;
      return true;
    }
    case 10: { // OR
      uint16_t res = static_cast<uint16_t>(a | b);
      set_zn(res);
      result = res;
      return true;
    }
    case 11: // AND
    case 12: { // TEST
      uint16_t res = static_cast<uint16_t>(a & b);
      set_zn(res);
      if (op == 12) {
        has_result = false;
        result = 0;
      } else {
        result = res;
      }
      return true;
    }
    case 13: { // STORE
      has_result = false;
      result = 0;
      return true;
    }
    default: {
      char buf[96];
      std::snprintf(buf, sizeof(buf), "invalid ALU op %u at pc=0x%06X", op, (cpu_.pc22() - 1u) & 0x3FFFFFu);
      out_fault = buf;
      return false;
    }
  }
}

bool Tc800Machine::execute_muls(uint16_t ins, uint32_t pc_before, bool is_signed, bool ext_len,
                                uint32_t& out_cycles, std::string& out_fault) {
  uint32_t ra = (ins >> 9) & 7u;
  uint32_t rb = ins & 7u;
  // Valid pointer regs are R1(1), R2(2), BP(5) -> bitmask 0x26 = 38, and ra != rb
  auto valid_ptr = [](uint32_t r) { return r <= 5u && ((1u << r) & 38u) != 0; };
  if (!valid_ptr(ra) || !valid_ptr(rb) || ra == rb) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "invalid MULS opcode 0x%04X at pc=0x%06X", ins, pc_before);
    out_fault = buf;
    return false;
  }

  uint16_t addr_a = cpu_.regs[ra];
  uint16_t addr_b = cpu_.regs[rb];
  uint32_t len_field = (ins >> 3) & 7u;
  uint32_t count = ext_len ? (len_field | 8u) : (len_field ? len_field : 16u);

  uint16_t history[16]{};
  int64_t acc = 0;
  uint32_t fra = cpu_.fra & 1u;

  for (uint32_t i = 0; i < count; ++i) {
    uint16_t wa = hw_.read_word((addr_a + i) & 0xFFFFu);
    uint16_t wb = hw_.read_word((addr_b + i) & 0xFFFFu);
    history[i] = wa;
    int64_t prod = is_signed
                       ? static_cast<int64_t>(static_cast<int16_t>(wa)) * static_cast<int64_t>(static_cast<int16_t>(wb))
                       : static_cast<int64_t>(static_cast<uint16_t>(wa)) * static_cast<int64_t>(static_cast<int16_t>(wb));
    acc += (prod << fra);
  }

  uint64_t uacc = static_cast<uint64_t>(acc);
  uint8_t ext4 = static_cast<uint8_t>((uacc >> 32) & 0x0Fu);
  cpu_.sb_ext[cpu_.sec_bank & 1u] = ext4;

  // S flag (bit 7 = 128) set if sign extension mismatch between bit 31 and ext4
  bool bit31 = (uacc & 0x80000000ULL) != 0;
  uint8_t expected_ext = bit31 ? 15u : 0u;
  uint16_t sr = static_cast<uint16_t>(cpu_.regs[6] & 0xFF7Fu);
  if (ext4 != expected_ext) {
    sr |= 0x0080u;
  }
  cpu_.regs[6] = sr;

  if (cpu_.fir_mov == 1 && count >= 2) {
    for (uint32_t i = count; i >= 2; --i) {
      hw_.write_word((addr_a + i) & 0xFFFFu, history[i - 1]);
    }
    hw_.write_word((addr_a + 1u) & 0xFFFFu, history[0]);
  }

  cpu_.regs[ra] = static_cast<uint16_t>(addr_a + count);
  cpu_.regs[rb] = static_cast<uint16_t>(addr_b + count);
  cpu_.regs[3] = static_cast<uint16_t>(uacc & 0xFFFFu);
  cpu_.regs[4] = static_cast<uint16_t>((uacc >> 16) & 0xFFFFu);
  out_cycles = count * 10u + 6u;
  return true;
}

bool Tc800Machine::step_cpu(uint32_t& out_cycles, std::string& out_fault) {
  uint32_t pc_before = cpu_.pc22();
  uint16_t ins = hw_.read_word(pc_before);
  cpu_.inst_count += 1;

  uint16_t sr_before = cpu_.regs[6];
  uint32_t pc_next = pc_before + 1u;
  cpu_.set_pc22(pc_next);
  uint16_t sr_after = cpu_.regs[6];

  uint8_t op = static_cast<uint8_t>((ins >> 12) & 0x0Fu);
  bool skip_irq_check = false;
  out_cycles = 2u;

  if (op == 15) {
    uint8_t op1 = static_cast<uint8_t>((ins >> 6) & 7u);
    switch (op1) {
      case 0: {
        if ((ins & 0xFFC0u) == 0xFE00u) {
          cpu_.set_ds(static_cast<uint16_t>(ins & 0x3Fu));
          out_cycles = 2u;
        } else {
          uint32_t rb = ins & 7u;
          uint32_t sub = ((ins & 0xF1F8u) - 0xF020u);
          if (sub == 0x0000u) { // Rb = DS
            cpu_.regs[rb] = static_cast<uint16_t>((sr_before >> 10) & 0x3Fu);
            out_cycles = 2u;
          } else if (sub == 0x0008u) { // DS = Rb
            cpu_.set_ds(cpu_.regs[rb]);
            out_cycles = 2u;
          } else if (sub == 0x0010u) { // Rb = FR
            cpu_.regs[rb] = cpu_.read_fr();
            out_cycles = 2u;
          } else if (sub == 0x0018u) { // FR = Rb
            cpu_.write_fr(cpu_.regs[rb]);
            out_cycles = 2u;
          } else {
            // MUL US: Ra (unsigned) * Rb (signed)
            uint32_t ra = (ins >> 9) & 7u;
            int32_t prod = static_cast<int32_t>(static_cast<int16_t>(cpu_.regs[rb])) *
                           static_cast<int32_t>(static_cast<uint16_t>(cpu_.regs[ra]));
            uint32_t uprod = static_cast<uint32_t>(prod);
            cpu_.regs[3] = static_cast<uint16_t>(uprod & 0xFFFFu);
            cpu_.regs[4] = static_cast<uint16_t>(uprod >> 16);
            out_cycles = 12u;
          }
        }
        break;
      }
      case 1: {
        if ((ins & 0xF3C0u) == 0xF040u) {
          // CALL far
          uint16_t target_pc = hw_.read_word(pc_next & 0x3FFFFFu);
          uint32_t ret_pc22 = pc_next + 1u;
          uint16_t sp = cpu_.regs[0];
          uint16_t ret_sr = static_cast<uint16_t>((sr_before & 0xFFC0u) | ((ret_pc22 >> 16) & 0x3Fu));
          hw_.write_word(sp, static_cast<uint16_t>(ret_pc22 & 0xFFFFu));
          hw_.write_word(static_cast<uint16_t>(sp - 1u), ret_sr);
          cpu_.regs[0] = static_cast<uint16_t>(sp - 2u);
          cpu_.regs[7] = target_pc;
          cpu_.regs[6] = static_cast<uint16_t>((sr_before & 0xFFC0u) | (ins & 0x3Fu));
          out_cycles = 9u;
        } else {
          char buf[96];
          std::snprintf(buf, sizeof(buf), "invalid F-op1=1 opcode 0x%04X at pc=0x%06X", ins, pc_before);
          out_fault = buf;
          return false;
        }
        break;
      }
      case 2: {
        if ((ins & 0xFFC0u) == 0xFE80u) {
          // JMP far
          uint16_t target_pc = hw_.read_word(pc_next & 0x3FFFFFu);
          cpu_.regs[6] = static_cast<uint16_t>((sr_before & 0xFFC0u) | (ins & 0x3Fu));
          cpu_.regs[7] = target_pc;
          out_cycles = 5u;
        } else {
          if (!execute_muls(ins, pc_before, false, false, out_cycles, out_fault)) return false;
        }
        break;
      }
      case 3: {
        if ((ins & 0xFFC0u) == 0xFEC0u) {
          // JMP MR
          cpu_.regs[7] = cpu_.regs[3];
          cpu_.regs[6] = static_cast<uint16_t>((sr_before & 0xFFC0u) | (cpu_.regs[4] & 0x3Fu));
          out_cycles = 5u;
        } else {
          if (!execute_muls(ins, pc_before, false, true, out_cycles, out_fault)) return false;
        }
        break;
      }
      case 4: {
        if ((ins & 0xF1F8u) == 0xF108u) {
          // MUL SS
          uint32_t ra = (ins >> 9) & 7u;
          uint32_t rb = ins & 7u;
          int32_t prod = static_cast<int32_t>(static_cast<int16_t>(cpu_.regs[rb])) *
                         static_cast<int32_t>(static_cast<int16_t>(cpu_.regs[ra]));
          uint32_t uprod = static_cast<uint32_t>(prod);
          cpu_.regs[3] = static_cast<uint16_t>(uprod & 0xFFFFu);
          cpu_.regs[4] = static_cast<uint16_t>(uprod >> 16);
          out_cycles = 12u;
        } else {
          char buf[96];
          std::snprintf(buf, sizeof(buf), "invalid F-op1=4 opcode 0x%04X at pc=0x%06X", ins, pc_before);
          out_fault = buf;
          return false;
        }
        break;
      }
      case 5: {
        if ((ins & 0x01FCu) == 0x0140u) {
          cpu_.irq_enable = static_cast<uint8_t>(ins & 1u);
          cpu_.fiq_enable = static_cast<uint8_t>((ins >> 1) & 1u);
          out_cycles = 2u;
        } else {
          uint16_t low9 = ins & 0x01FFu;
          if (low9 >= 0x0144u && low9 <= 0x014Fu) {
            out_cycles = 2u;
            switch (low9) {
              case 0x0144u: cpu_.fir_mov = 1; break;
              case 0x0145u: cpu_.fir_mov = 0; break;
              case 0x0146u: cpu_.fra = 0; break;
              case 0x0147u: cpu_.fra = 1; break;
              case 0x0148u: cpu_.irq_enable = 0; break;
              case 0x0149u: cpu_.irq_enable = 1; break;
              case 0x014Au: cpu_.set_sb(0); break;
              case 0x014Bu: cpu_.set_sb(1); break;
              case 0x014Cu: cpu_.fiq_enable = 0; break;
              case 0x014Du: cpu_.nested_irq = 0; break;
              case 0x014Eu: cpu_.fiq_enable = 1; break;
              case 0x014Fu: cpu_.nested_irq = 1; break;
            }
          } else {
            uint16_t ctrl = ins & 0x01E7u;
            switch (ctrl) {
              case 0x0160u: software_break(); out_cycles = 8u; break;
              case 0x0161u: call_register(); out_cycles = 9u; break;
              case 0x0162u: divs_step(); out_cycles = 2u; break;
              case 0x0163u: divq_step(); out_cycles = 2u; break;
              case 0x0164u: { // EXP
                int16_t r4s = static_cast<int16_t>(cpu_.regs[4]);
                uint32_t v = (r4s < 0) ? (static_cast<uint32_t>(~r4s) & 0xFFFFu)
                                       : (static_cast<uint32_t>(r4s) & 0xFFFFu);
                cpu_.regs[2] = static_cast<uint16_t>(clz32(v) - 17u);
                out_cycles = 2u;
                break;
              }
              case 0x0165u: out_cycles = 2u; break; // NOP
              default: {
                char buf[96];
                std::snprintf(buf, sizeof(buf), "invalid control opcode 0x%04X at pc=0x%06X", ins, pc_before);
                out_fault = buf;
                return false;
              }
            }
          }
        }
        break;
      }
      case 6: {
        if (!execute_muls(ins, pc_before, true, false, out_cycles, out_fault)) return false;
        break;
      }
      case 7: {
        if (!execute_muls(ins, pc_before, true, true, out_cycles, out_fault)) return false;
        break;
      }
    }
  } else if ((ins & 0x0F80u) == 0x0E00u) {
    out_cycles = execute_branch(ins);
  } else if (op == 14) {
    if ((ins & 0xE1F8u) == 0xE008u) {
      // MUL UU
      uint32_t ra = (ins >> 9) & 7u;
      uint32_t rb = ins & 7u;
      uint32_t prod = static_cast<uint32_t>(cpu_.regs[ra]) * static_cast<uint32_t>(cpu_.regs[rb]);
      cpu_.regs[3] = static_cast<uint16_t>(prod & 0xFFFFu);
      cpu_.regs[4] = static_cast<uint16_t>(prod >> 16);
      out_cycles = 12u;
    } else if ((ins & 0xE188u) == 0xE108u) {
      // Shift / rotate by Rb
      uint32_t ra = (ins >> 9) & 7u;
      uint32_t rb = ins & 7u;
      uint16_t a_u = cpu_.regs[ra];
      int16_t a_s = static_cast<int16_t>(a_u);
      uint16_t b_u = cpu_.regs[rb];
      uint32_t cnt = b_u & 31u;
      uint32_t rot = b_u & 15u;
      uint32_t sh_op = (ins >> 4) & 7u;
      switch (sh_op) {
        case 0: // ASR
          cpu_.regs[ra] = static_cast<uint16_t>(static_cast<int32_t>(a_s) >> cnt);
          break;
        case 1: { // ASROR
          int32_t v = (static_cast<int32_t>(static_cast<uint32_t>(a_u) << 16)) >> cnt;
          uint32_t uv = static_cast<uint32_t>(v);
          cpu_.regs[4] = static_cast<uint16_t>(uv >> 16);
          cpu_.regs[3] = static_cast<uint16_t>(cpu_.regs[3] | (uv & 0xFFFFu));
          break;
        }
        case 2: // LSL
          cpu_.regs[ra] = (cnt < 16u) ? static_cast<uint16_t>(a_u << cnt) : 0u;
          break;
        case 3: { // LSLOR
          uint32_t v = static_cast<uint32_t>(a_u) << cnt;
          cpu_.regs[3] = static_cast<uint16_t>(v & 0xFFFFu);
          cpu_.regs[4] = static_cast<uint16_t>(cpu_.regs[4] | (v >> 16));
          break;
        }
        case 4: // LSR
          cpu_.regs[ra] = (cnt < 16u) ? static_cast<uint16_t>(a_u >> cnt) : 0u;
          break;
        case 5: { // LSROR
          uint32_t v = (static_cast<uint32_t>(a_u) << 16) >> cnt;
          cpu_.regs[4] = static_cast<uint16_t>(v >> 16);
          cpu_.regs[3] = static_cast<uint16_t>(cpu_.regs[3] | (v & 0xFFFFu));
          break;
        }
        case 6: // ROL
          cpu_.regs[ra] = static_cast<uint16_t>((a_u << rot) | (a_u >> ((16u - rot) & 15u)));
          break;
        case 7: // ROR
          cpu_.regs[ra] = static_cast<uint16_t>((a_u >> rot) | (a_u << ((16u - rot) & 15u)));
          break;
      }
      out_cycles = 5u;
    } else {
      // Bit manipulation instructions
      uint32_t ra = (ins >> 9) & 7u;
      uint32_t rb = ins & 7u;
      bool is_reg = false;
      uint32_t mem_addr = 0;
      uint32_t bit_idx = 0;
      if ((ins & 0xE1C8u) == 0xE000u) {
        is_reg = true;
        bit_idx = cpu_.regs[rb] & 0x0Fu;
      } else if ((ins & 0xE1C0u) == 0xE040u) {
        is_reg = true;
        bit_idx = ins & 0x0Fu;
      } else if ((ins & 0xE1C0u) == 0xE180u) {
        is_reg = false;
        mem_addr = cpu_.regs[ra];
        bit_idx = ins & 0x0Fu;
      } else if ((ins & 0xE1C0u) == 0xE1C0u) {
        is_reg = false;
        mem_addr = (static_cast<uint32_t>(sr_before & 0xFC00u) << 6) | cpu_.regs[ra];
        bit_idx = ins & 0x0Fu;
      } else if (((ins & 0xE1C8u) | 0x0040u) == 0xE140u) {
        is_reg = false;
        uint32_t ds_hi = (ins & 0x0040u) ? (static_cast<uint32_t>(sr_before & 0xFC00u) << 6) : 0u;
        mem_addr = ds_hi | cpu_.regs[ra];
        bit_idx = cpu_.regs[rb] & 0x0Fu;
      } else {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "invalid extended opcode 0x%04X at pc=0x%06X", ins, pc_before);
        out_fault = buf;
        return false;
      }

      uint16_t val = is_reg ? cpu_.regs[ra] : hw_.read_word(mem_addr);
      uint16_t mask = static_cast<uint16_t>(1u << bit_idx);
      uint16_t sr = static_cast<uint16_t>(sr_after & 0xFEFFu);
      if ((val & mask) == 0) sr |= 0x0100u; // Z flag
      cpu_.regs[6] = sr;
      out_cycles = 5u;

      uint32_t bit_op = (ins >> 4) & 3u;
      if (bit_op != 0) {
        if (bit_op == 1) val = static_cast<uint16_t>(val | mask);
        else if (bit_op == 2) val = static_cast<uint16_t>(val & ~mask);
        else val = static_cast<uint16_t>(val ^ mask);
        if (is_reg) cpu_.regs[ra] = val;
        else hw_.write_word(mem_addr, val);
      }
    }
  } else {
    // General instructions (op = 0..13)
    uint32_t ra = (ins >> 9) & 7u;
    uint32_t op1 = (ins >> 6) & 7u;
    uint32_t opn = (ins >> 3) & 7u;
    uint32_t rb = ins & 7u;

    if (op1 == 2 && op == 13) {
      // PUSH
      for (uint32_t i = 0; i < opn; ++i) {
        uint32_t reg_idx = ra - i;
        uint16_t sp = cpu_.regs[rb];
        hw_.write_word(sp, cpu_.regs[reg_idx & 7u]);
        cpu_.regs[rb] = static_cast<uint16_t>(sp - 1u);
      }
      out_cycles = 4u + 2u * opn;
    } else if (op1 == 2 && op == 9) {
      if (ins == 0x9A98u) {
        // RETI
        skip_irq_check = true;
        if (cpu_.nested_irq) {
          uint16_t sp1 = static_cast<uint16_t>(cpu_.regs[0] + 1u);
          uint16_t fr = hw_.read_word(sp1);
          cpu_.write_fr(fr);
          cpu_.regs[0] = sp1;
        }
        uint16_t sp = cpu_.regs[0];
        uint16_t sr_pop = hw_.read_word(static_cast<uint16_t>(sp + 1u));
        uint16_t pc_pop = hw_.read_word(static_cast<uint16_t>(sp + 2u));
        cpu_.regs[0] = static_cast<uint16_t>(sp + 2u);
        cpu_.regs[6] = sr_pop;
        cpu_.regs[7] = pc_pop;
        cpu_.sb_ext[cpu_.sec_bank & 1u] &= 0x0Fu;
        if (cpu_.in_fiq) {
          cpu_.in_fiq = 0;
          cpu_.sec_bank = cpu_.in_irq;
        } else {
          cpu_.in_irq = 0;
          cpu_.sec_bank = 0;
        }
        out_cycles = 8u;
      } else {
        // POP (including RETF = 0x9A90)
        uint16_t last_val = 0;
        for (uint32_t i = 1; i <= opn; ++i) {
          uint16_t addr = static_cast<uint16_t>(cpu_.regs[rb] + 1u);
          cpu_.regs[rb] = addr;
          last_val = hw_.read_word(addr);
          uint32_t dst = ra + i;
          if (dst < 8u) {
            cpu_.regs[dst] = last_val;
          }
        }
        if (ins != 0x9A90u) {
          uint16_t sr = static_cast<uint16_t>(cpu_.regs[6] & 0xFCFFu);
          if (last_val & 0x8000u) sr |= 0x0200u;
          if (last_val == 0) sr |= 0x0100u;
          cpu_.regs[6] = sr;
        }
        out_cycles = 4u + 2u * opn;
      }
    } else {
      // Standard ALU / Load / Store addressing modes
      uint16_t lhs = cpu_.regs[ra];
      uint16_t rhs = 0;
      uint32_t ea = 0;
      bool write_mem_result = false;

      switch (op1) {
        case 0: { // [BP + imm6]
          ea = static_cast<uint16_t>(cpu_.regs[5] + (ins & 0x3Fu));
          out_cycles = 6u;
          rhs = (op == 13) ? 0u : hw_.read_word(ea);
          break;
        }
        case 1: { // imm6
          rhs = static_cast<uint16_t>(ins & 0x3Fu);
          out_cycles = 2u;
          break;
        }
        case 7: { // [imm6] (direct zero-page)
          ea = ins & 0x3Fu;
          out_cycles = (ra == 7u) ? 6u : 5u;
          rhs = (op == 13) ? 0u : hw_.read_word(ea);
          break;
        }
        case 3: { // Indirect [Rb], [Rb--], [Rb++], [++Rb] (16-bit or 22-bit DS)
          bool is_far = (opn >= 4u);
          uint32_t mode = opn & 3u;
          uint16_t r_val = cpu_.regs[rb];
          if (mode == 3u) {
            r_val = static_cast<uint16_t>(r_val + 1u);
            cpu_.regs[rb] = r_val;
            if (is_far && r_val == 0) {
              cpu_.regs[6] = static_cast<uint16_t>(cpu_.regs[6] + 1024u);
            }
          }
          if (is_far) {
            ea = (static_cast<uint32_t>(cpu_.regs[6] & 0xFC00u) << 6) | r_val;
          } else {
            ea = r_val;
          }
          if (mode == 1u) {
            uint16_t prev = r_val;
            cpu_.regs[rb] = static_cast<uint16_t>(r_val - 1u);
            if (is_far && prev == 0) {
              cpu_.regs[6] = static_cast<uint16_t>(cpu_.regs[6] - 1024u);
            }
          } else if (mode == 2u) {
            uint32_t next_r = static_cast<uint32_t>(r_val) + 1u;
            cpu_.regs[rb] = static_cast<uint16_t>(next_r);
            if (is_far && (next_r & 0xFFFFu) != next_r) {
              cpu_.regs[6] = static_cast<uint16_t>(cpu_.regs[6] + 1024u);
            }
          }
          out_cycles = (ra == 7u) ? 7u : 6u;
          rhs = (op == 13) ? 0u : hw_.read_word(ea);
          break;
        }
        case 4: {
          uint16_t rb_val = cpu_.regs[rb];
          if (opn == 0u) {
            rhs = rb_val;
            out_cycles = (ra == 7u) ? 5u : 3u;
          } else if (opn == 1u) {
            lhs = rb_val;
            rhs = fetch_extension();
            out_cycles = (ra == 7u) ? 5u : 4u;
          } else if (opn == 2u) {
            lhs = rb_val;
            ea = fetch_extension();
            rhs = (op == 13) ? 0u : hw_.read_word(ea);
            out_cycles = (ra == 7u) ? 8u : 7u;
          } else if (opn == 3u) {
            lhs = rb_val;
            ea = fetch_extension();
            rhs = cpu_.regs[ra];
            write_mem_result = true;
            out_cycles = (ra == 7u) ? 8u : 7u;
          } else {
            // ASR 1..4 with shift buffer
            uint8_t& sb = cpu_.sb_ext[cpu_.sec_bank & 1u];
            uint32_t combined = (static_cast<uint32_t>(rb_val) << 4) | sb;
            if (static_cast<int16_t>(rb_val) < 0) combined |= 0x00F00000u;
            uint32_t sh = opn - 3u;
            uint32_t res = combined >> sh;
            sb = static_cast<uint8_t>(res & 0x0Fu);
            rhs = static_cast<uint16_t>(res >> 4);
            out_cycles = (ra == 7u) ? 5u : 3u;
          }
          break;
        }
        case 5: {
          uint16_t rb_val = cpu_.regs[rb];
          uint8_t& sb = cpu_.sb_ext[cpu_.sec_bank & 1u];
          if (opn < 4u) {
            // LSL 1..4
            uint32_t sh = opn + 1u;
            uint32_t res = ((static_cast<uint32_t>(sb) << 16) | rb_val) << sh;
            sb = static_cast<uint8_t>((res >> 16) & 0x0Fu);
            rhs = static_cast<uint16_t>(res & 0xFFFFu);
          } else {
            // LSR 1..4
            uint32_t sh = opn - 3u;
            uint32_t res = ((static_cast<uint32_t>(rb_val) << 4) | sb) >> sh;
            sb = static_cast<uint8_t>(res & 0x0Fu);
            rhs = static_cast<uint16_t>(res >> 4);
          }
          out_cycles = (ra == 7u) ? 5u : 3u;
          break;
        }
        case 6: {
          uint16_t rb_val = cpu_.regs[rb];
          uint8_t& sb = cpu_.sb_ext[cpu_.sec_bank & 1u];
          uint32_t ring = (static_cast<uint32_t>(sb) << 20) | (static_cast<uint32_t>(rb_val) << 4) | sb;
          if (opn < 4u) {
            // ROL 1..4
            uint32_t sh = opn + 1u;
            uint32_t res = ring << sh;
            sb = static_cast<uint8_t>((res >> 20) & 0x0Fu);
            rhs = static_cast<uint16_t>((res >> 4) & 0xFFFFu);
          } else {
            // ROR 1..4
            uint32_t sh = opn - 3u;
            uint32_t res = ring >> sh;
            sb = static_cast<uint8_t>(res & 0x0Fu);
            rhs = static_cast<uint16_t>((res >> 4) & 0xFFFFu);
          }
          out_cycles = (ra == 7u) ? 5u : 3u;
          break;
        }
        default: {
          char buf[96];
          std::snprintf(buf, sizeof(buf), "invalid addressing mode op1=7 opcode 0x%04X at pc=0x%06X", ins, pc_before);
          out_fault = buf;
          return false;
        }
      }

      bool has_result = false;
      uint16_t res = 0;
      if (!alu_op(op, lhs, rhs, ra != 7u, has_result, res, out_fault)) {
        return false;
      }
      if (has_result) {
        if (write_mem_result) {
          hw_.write_word(ea, res);
        } else {
          cpu_.regs[ra] = res;
        }
      } else if (op == 13) {
        hw_.write_word(ea, lhs);
      }
    }
  }

  // Post-instruction IRQ check (skipped on RETI)
  if (!skip_irq_check && cpu_.irq_enable == 1 && (cpu_.in_irq != 1 || cpu_.nested_irq == 1)) {
    for (uint8_t i = 0; i < 8; ++i) {
      if (cpu_.irq_lines[i] == 1 && i < cpu_.pri) {
        enter_irq(i);
        out_cycles += 8u;
        break;
      }
    }
  }

  return true;
}

} // namespace tc800
