// z80core.h — live Z80 core for the pump (sound-driver timing).
// Models the Genesis Z80 running the game's sound driver (ROM 0x15C92, len
// 0xC2C). The driver protocol: 68K uploads batch to Z80 $38..$BB, sets
// $BD=1; driver consumes (CALL 088C, blocking playback) then clears $BD=0.
// 68K F_17b20 samples $BD once per frame: !=0 skip, ==0 compose+upload.
// Without a live Z80, $BD never clears and music state diverges at song
// start (frame ~216). This core makes $BD timing emergent and exact.
//
// Design notes:
// - State + 8KB RAM (pump_z80[], mirrored 2000-3FFF). YM2612 4000-4003:
//   writes dropped+counted, reads return 0 (driver never polls status).
// - Bank area 8000-FFFF: data/code fetch returns 0xFF and sets trap flag
//   (driver is not expected to touch it; trap tells us if it does).
// - A11100 (busreq) / A11200 (reset) are modeled by the pump's TMSS path:
//   bus held or reset asserted freezes the Z80 (no budget consumed).
// - Interrupts: never raised (YM IRQ unconnected). EI/DI/IM update flags.
// - Scheduling: z80_sync() at every 68K Z80-bus access and at frame
//   boundary; budget = 68K mclk delta * (3.579545/7.670454).
// - Unimplemented opcode -> Z80.trapped=1 with PC/op recorded, execution
//   stops (coverage-driven completion: implement what traps).

#ifndef Z80CORE_H
#define Z80CORE_H

#include <stdint.h>
#include <stdio.h>

typedef struct {
  uint16_t AF, BC, DE, HL, IX, IY, SP, PC;
  uint16_t AF_, BC_, DE_, HL_;   // Z80 shadow registers (EXX / EX AF,AF')
  uint8_t R, I;
  uint8_t IFF1, IFF2, IM;
  uint8_t reset_held;   // A11200 asserted (1) / released (0)
  uint8_t bus_held;     // A11100 requested (1) / released (0)
  uint8_t started;      // set on first reset release
  uint8_t trapped;
  uint16_t trap_pc;
  uint8_t trap_op, trap_ex;
  long cycles;          // total Z80 cycles executed
  long last_mclk;       // 68K mclk at last sync
  unsigned long ym_writes;
  unsigned long steps;
} z80_t;

static z80_t Z80;

// ---- flag bits ----
#define ZF_S 0x80
#define ZF_Z 0x40
#define ZF_Y 0x20
#define ZF_H 0x10
#define ZF_X 0x08
#define ZF_PV 0x04
#define ZF_N 0x02
#define ZF_C 0x01

static inline uint8_t zA(void) { return Z80.AF >> 8; }
static inline uint8_t zF(void) { return Z80.AF & 0xFF; }
static inline void zsetA(uint8_t v) { Z80.AF = (Z80.AF & 0x00FF) | ((uint16_t)v << 8); }
static inline void zsetF(uint8_t v) { Z80.AF = (Z80.AF & 0xFF00) | v; }
static inline uint8_t zB(void) { return Z80.BC >> 8; }
static inline uint8_t zC(void) { return Z80.BC & 0xFF; }
static inline uint8_t zD(void) { return Z80.DE >> 8; }
static inline uint8_t zE(void) { return Z80.DE & 0xFF; }
static inline uint8_t zH(void) { return Z80.HL >> 8; }
static inline uint8_t zL(void) { return Z80.HL & 0xFF; }

// ---- memory ----
static inline uint8_t z80_rd(uint16_t a) {
  if (a < 0x4000) return pump_z80[a & 0x1FFF];
  if (a < 0x4004) return 0;          // YM status: ready, timers expired
  if (a < 0x6000) return 0xFF;        // open bus
  if (a < 0x8000) return 0;          // bank register area (write-only)
  Z80.trapped = 1; Z80.trap_pc = Z80.PC; Z80.trap_op = 0xF1; Z80.trap_ex = a >> 8;
  return 0xFF;                       // banked 68K area: unexpected
}
static inline void z80_wr(uint16_t a, uint8_t v) {
  if (a < 0x4000) { pump_z80[a & 0x1FFF] = v; return; }
  if (a < 0x4004) { Z80.ym_writes++; pump_cnt_ym++; return; }  // YM: drop
  if (a < 0x8000) return;            // bank register: ignore
  Z80.trapped = 1; Z80.trap_pc = Z80.PC; Z80.trap_op = 0xF2; Z80.trap_ex = v;
}
static inline uint8_t zfetch(void) {
  uint8_t v = z80_rd(Z80.PC);
  Z80.PC++;
  return v;
}
static inline void zpush(uint16_t v) {
  Z80.SP--; z80_wr(Z80.SP, v >> 8);
  Z80.SP--; z80_wr(Z80.SP, v & 0xFF);
}
static inline uint16_t zpop(void) {
  uint8_t lo = z80_rd(Z80.SP); Z80.SP++;
  uint8_t hi = z80_rd(Z80.SP); Z80.SP++;
  return ((uint16_t)hi << 8) | lo;
}

// ---- ALU helpers (exact Z80 flags incl X/Y) ----
static inline void z_logic(uint8_t r, uint8_t op) {
  // op: 0=AND 1=XOR 2=OR
  uint8_t f = 0;
  if (r == 0) f |= ZF_Z;
  if (r & 0x80) f |= ZF_S;
  if (__builtin_parity(r) == 0) f |= ZF_PV;
  if (op == 0) f |= ZF_H;
  f |= r & (ZF_X | ZF_Y);
  zsetF(f);
}
static inline void z_add(uint8_t v, uint8_t carry) {
  uint8_t a = zA();
  unsigned r = (unsigned)a + v + carry;
  uint8_t f = 0;
  if ((r & 0xFF) == 0) f |= ZF_Z;
  if (r & 0x80) f |= ZF_S;
  if (((a & 0xF) + (v & 0xF) + carry) > 0xF) f |= ZF_H;
  if (r > 0xFF) f |= ZF_C;
  if (((a ^ r) & (v ^ r) & 0x80) != 0) f |= ZF_PV;
  f |= (r & (ZF_X | ZF_Y));
  zsetA(r & 0xFF); zsetF(f);
}
static inline void z_sub(uint8_t v, uint8_t carry) {
  uint8_t a = zA();
  unsigned r = (unsigned)a - v - carry;
  uint8_t f = ZF_N;
  if ((r & 0xFF) == 0) f |= ZF_Z;
  if (r & 0x80) f |= ZF_S;
  if ((a & 0xF) < ((v & 0xF) + carry)) f |= ZF_H;
  if (a < (unsigned)v + carry) f |= ZF_C;
  if (((a ^ v) & (a ^ r) & 0x80) != 0) f |= ZF_PV;
  f |= (r & (ZF_X | ZF_Y));
  zsetA(r & 0xFF); zsetF(f);
}
static inline void z_cp(uint8_t v) {
  uint8_t save = zA();
  z_sub(v, 0);
  zsetA(save);
}
static inline void z_inc8(uint8_t v, uint8_t *out) {
  uint8_t r = v + 1;
  uint8_t f = zF() & ZF_C;
  if (r == 0) f |= ZF_Z;
  if (r & 0x80) f |= ZF_S;
  if ((v & 0xF) == 0xF) f |= ZF_H;
  if (v == 0x7F) f |= ZF_PV;
  f |= r & (ZF_X | ZF_Y);
  zsetF(f); *out = r;
}
static inline void z_dec8(uint8_t v, uint8_t *out) {
  uint8_t r = v - 1;
  uint8_t f = (zF() & ZF_C) | ZF_N;
  if (r == 0) f |= ZF_Z;
  if (r & 0x80) f |= ZF_S;
  if ((v & 0xF) == 0x0) f |= ZF_H;
  if (v == 0x80) f |= ZF_PV;
  f |= r & (ZF_X | ZF_Y);
  zsetF(f); *out = r;
}
static inline void z_add16(uint16_t *dst, uint16_t v) {
  unsigned r = (unsigned)*dst + v;
  uint8_t f = zF() & (ZF_S | ZF_Z | ZF_PV);
  if (((*dst & 0xFFF) + (v & 0xFFF)) > 0xFFF) f |= ZF_H;
  if (r > 0xFFFF) f |= ZF_C;
  f |= ((r >> 8) & (ZF_X | ZF_Y));
  *dst = r & 0xFFFF; zsetF(f);
}
static inline void z_adc16(uint16_t v) {
  unsigned c = (zF() & ZF_C) ? 1 : 0;
  unsigned r = (unsigned)Z80.HL + v + c;
  uint8_t f = 0;
  if ((r & 0xFFFF) == 0) f |= ZF_Z;
  if (r & 0x8000) f |= ZF_S;
  if (((Z80.HL & 0xFFF) + (v & 0xFFF) + c) > 0xFFF) f |= ZF_H;
  if (r > 0xFFFF) f |= ZF_C;
  if (((Z80.HL ^ r) & (v ^ r) & 0x8000) != 0) f |= ZF_PV;
  f |= ((r >> 8) & (ZF_X | ZF_Y));
  Z80.HL = r & 0xFFFF; zsetF(f);
}
static inline void z_sbc16(uint16_t v) {
  unsigned c = (zF() & ZF_C) ? 1 : 0;
  unsigned r = (unsigned)Z80.HL - v - c;
  uint8_t f = ZF_N;
  if ((r & 0xFFFF) == 0) f |= ZF_Z;
  if (r & 0x8000) f |= ZF_S;
  if ((Z80.HL & 0xFFF) < ((v & 0xFFF) + c)) f |= ZF_H;
  if (Z80.HL < (unsigned)v + c) f |= ZF_C;
  if (((Z80.HL ^ v) & (Z80.HL ^ r) & 0x8000) != 0) f |= ZF_PV;
  f |= ((r >> 8) & (ZF_X | ZF_Y));
  Z80.HL = r & 0xFFFF; zsetF(f);
}
static inline uint8_t z_bit(uint8_t n, uint8_t v) {
  // returns cycles (8 reg / 12 mem handled by caller); sets flags
  uint8_t f = (zF() & ZF_C) | ZF_H;
  if (((v >> n) & 1) == 0) f |= ZF_Z | ZF_PV;
  if (n == 7 && (v & 0x80)) f |= ZF_S;
  f |= v & (ZF_X | ZF_Y);
  zsetF(f);
  return 0;
}

// register access by 3-bit id (for CB/main ALU)
static inline uint8_t zreg(uint8_t id) {
  switch (id) {
    case 0: return zB(); case 1: return zC(); case 2: return zD();
    case 3: return zE(); case 4: return zH(); case 5: return zL();
    case 7: return zA(); default: return 0;
  }
}
static inline void zsetreg(uint8_t id, uint8_t v) {
  switch (id) {
    case 0: Z80.BC = (Z80.BC & 0x00FF) | ((uint16_t)v << 8); break;
    case 1: Z80.BC = (Z80.BC & 0xFF00) | v; break;
    case 2: Z80.DE = (Z80.DE & 0x00FF) | ((uint16_t)v << 8); break;
    case 3: Z80.DE = (Z80.DE & 0xFF00) | v; break;
    case 4: Z80.HL = (Z80.HL & 0x00FF) | ((uint16_t)v << 8); break;
    case 5: Z80.HL = (Z80.HL & 0xFF00) | v; break;
    case 7: zsetA(v); break; default: break;
  }
}
// IX/IY high/low byte access
static inline uint8_t zixreg(uint16_t ix, uint8_t id) {
  switch (id) {
    case 4: return ix >> 8; case 5: return ix & 0xFF; default: return 0;
  }
}
static inline void zsetixreg(uint16_t *ix, uint8_t id, uint8_t v) {
  if (id == 4) *ix = (*ix & 0x00FF) | ((uint16_t)v << 8);
  else if (id == 5) *ix = (*ix & 0xFF00) | v;
}

// ---- single step; returns Z80 cycles used (0 if trapped) ----
static int z80_step(void) {
  Z80.R = (Z80.R & 0x80) | ((Z80.R + 1) & 0x7F);
  Z80.steps++;
  uint16_t pc = Z80.PC;
  uint8_t op = zfetch();
  switch (op) {
    case 0x00: return 4;                                   // NOP
    case 0x76: Z80.trapped = 1; Z80.trap_pc = pc; Z80.trap_op = op; return 0;  // HALT: trap (verify never hit)
    case 0xF3: Z80.IFF1 = Z80.IFF2 = 0; return 4;          // DI
    case 0xFB: Z80.IFF1 = Z80.IFF2 = 1; return 4;          // EI
    case 0x08: { uint16_t t = Z80.AF; Z80.AF = Z80.AF_; Z80.AF_ = t; return 4; }  // EX AF,AF'
    case 0xD9: { uint16_t t; t = Z80.BC; Z80.BC = Z80.BC_; Z80.BC_ = t;  // EXX
      t = Z80.DE; Z80.DE = Z80.DE_; Z80.DE_ = t;
      t = Z80.HL; Z80.HL = Z80.HL_; Z80.HL_ = t; return 4; }
    case 0x40: case 0x41: case 0x42: case 0x43:
    case 0x44: case 0x45: case 0x46: case 0x47:
    case 0x48: case 0x49: case 0x4A: case 0x4B:
    case 0x4C: case 0x4D: case 0x4E: case 0x4F:
    case 0x50: case 0x51: case 0x52: case 0x53:
    case 0x54: case 0x55: case 0x56: case 0x57:
    case 0x58: case 0x59: case 0x5A: case 0x5B:
    case 0x5C: case 0x5D: case 0x5E: case 0x5F:
    case 0x60: case 0x61: case 0x62: case 0x63:
    case 0x64: case 0x65: case 0x66: case 0x67:
    case 0x68: case 0x69: case 0x6A: case 0x6B:
    case 0x6C: case 0x6D: case 0x6E: case 0x6F:
    case 0x70: case 0x71: case 0x72: case 0x73:
    case 0x74: case 0x75: case 0x77: case 0x78:
    case 0x79: case 0x7A: case 0x7B: case 0x7C:
    case 0x7D: case 0x7E: case 0x7F: {                        // LD r,r' (except HALT)
      uint8_t dst = (op >> 3) & 7, src = op & 7;
      uint8_t v = (src == 6) ? z80_rd(Z80.HL) : zreg(src);
      if (dst == 6) z80_wr(Z80.HL, v); else zsetreg(dst, v);
      return ((src == 6 || dst == 6) ? 7 : 4);
    }
    case 0xE9: Z80.PC = Z80.HL; return 4;                 // JP (HL)
    case 0xC9: Z80.PC = zpop(); return 10;                // RET
    case 0xC3: { uint8_t lo = zfetch(), hi = zfetch(); Z80.PC = ((uint16_t)hi << 8) | lo; return 10; }
    case 0xCD: { uint8_t lo = zfetch(), hi = zfetch(); zpush(Z80.PC); Z80.PC = ((uint16_t)hi << 8) | lo; return 17; }
    case 0xC7: case 0xCF: case 0xD7: case 0xDF:
    case 0xE7: case 0xEF: case 0xF7: case 0xFF:
      zpush(Z80.PC); Z80.PC = op & 0x38; return 11;       // RST
    case 0x18: { int8_t d = (int8_t)zfetch(); Z80.PC += d; return 12; }  // JR
    case 0x20: case 0x28: case 0x30: case 0x38: {          // JR cc
      int8_t d = (int8_t)zfetch();
      int take = 0;
      if (op == 0x20) take = !(zF() & ZF_Z);
      else if (op == 0x28) take = (zF() & ZF_Z);
      else if (op == 0x30) take = !(zF() & ZF_C);
      else take = (zF() & ZF_C);
      if (take) { Z80.PC += d; return 12; }
      return 7;
    }
    case 0x10: { int8_t d = (int8_t)zfetch();              // DJNZ
      uint8_t b = zB() - 1; zsetreg(0, b);
      if (b) { Z80.PC += d; return 13; }
      return 8;
    }
    case 0xC2: case 0xCA: case 0xD2: case 0xDA:
    case 0xE2: case 0xEA: case 0xF2: case 0xFA: {          // JP cc,nn
      uint8_t lo = zfetch(), hi = zfetch();
      int take = 0;
      switch ((op >> 3) & 7) {
        case 0: take = !(zF() & ZF_Z); break;
        case 1: take = (zF() & ZF_Z); break;
        case 2: take = !(zF() & ZF_C); break;
        case 3: take = (zF() & ZF_C); break;
        case 4: take = !(zF() & ZF_PV); break;
        case 5: take = (zF() & ZF_PV); break;
        case 6: take = !(zF() & ZF_S); break;
        default: take = (zF() & ZF_S); break;
      }
      if (take) Z80.PC = ((uint16_t)hi << 8) | lo;
      return 10;
    }
    case 0xC4: case 0xCC: case 0xD4: case 0xDC:
    case 0xE4: case 0xEC: case 0xF4: case 0xFC: {          // CALL cc,nn
      uint8_t lo = zfetch(), hi = zfetch();
      int take = 0;
      switch ((op >> 3) & 7) {
        case 0: take = !(zF() & ZF_Z); break;
        case 1: take = (zF() & ZF_Z); break;
        case 2: take = !(zF() & ZF_C); break;
        case 3: take = (zF() & ZF_C); break;
        case 4: take = !(zF() & ZF_PV); break;
        case 5: take = (zF() & ZF_PV); break;
        case 6: take = !(zF() & ZF_S); break;
        default: take = (zF() & ZF_S); break;
      }
      if (take) { zpush(Z80.PC); Z80.PC = ((uint16_t)hi << 8) | lo; return 17; }
      return 10;
    }
    case 0xC0: case 0xC8: case 0xD0: case 0xD8:
    case 0xE0: case 0xE8: case 0xF0: case 0xF8: {          // RET cc
      int take = 0;
      switch ((op >> 3) & 7) {
        case 0: take = !(zF() & ZF_Z); break;
        case 1: take = (zF() & ZF_Z); break;
        case 2: take = !(zF() & ZF_C); break;
        case 3: take = (zF() & ZF_C); break;
        case 4: take = !(zF() & ZF_PV); break;
        case 5: take = (zF() & ZF_PV); break;
        case 6: take = !(zF() & ZF_S); break;
        default: take = (zF() & ZF_S); break;
      }
      if (take) { Z80.PC = zpop(); return 11; }
      return 5;
    }
    case 0x01: case 0x11: case 0x21: case 0x31: {         // LD rp,nn
      uint8_t lo = zfetch(), hi = zfetch();
      uint16_t v = ((uint16_t)hi << 8) | lo;
      if (op == 0x01) Z80.BC = v; else if (op == 0x11) Z80.DE = v;
      else if (op == 0x21) Z80.HL = v; else Z80.SP = v;
      return 10;
    }
    case 0x09: case 0x19: case 0x29: case 0x39:            // ADD HL,rp
      z_add16(&Z80.HL, op == 0x09 ? Z80.BC : op == 0x19 ? Z80.DE : op == 0x29 ? Z80.HL : Z80.SP);
      return 11;
    case 0x03: case 0x13: case 0x23: case 0x33:            // INC rp
      if (op == 0x03) Z80.BC++; else if (op == 0x13) Z80.DE++;
      else if (op == 0x23) Z80.HL++; else Z80.SP++;
      return 6;
    case 0x0B: case 0x1B: case 0x2B: case 0x3B:            // DEC rp
      if (op == 0x0B) Z80.BC--; else if (op == 0x1B) Z80.DE--;
      else if (op == 0x2B) Z80.HL--; else Z80.SP--;
      return 6;
    case 0x02: z80_wr(Z80.BC, zA()); return 7;            // LD (BC),A
    case 0x12: z80_wr(Z80.DE, zA()); return 7;            // LD (DE),A
    case 0x0A: zsetA(z80_rd(Z80.BC)); return 7;           // LD A,(BC)
    case 0x1A: zsetA(z80_rd(Z80.DE)); return 7;           // LD A,(DE)
    case 0x32: { uint8_t lo = zfetch(), hi = zfetch(); z80_wr(((uint16_t)hi << 8) | lo, zA()); return 13; }
    case 0x3A: { uint8_t lo = zfetch(), hi = zfetch(); zsetA(z80_rd(((uint16_t)hi << 8) | lo)); return 13; }
    case 0x2A: { uint8_t lo = zfetch(), hi = zfetch();
      uint16_t a = ((uint16_t)hi << 8) | lo;
      Z80.HL = ((uint16_t)z80_rd(a + 1) << 8) | z80_rd(a); return 16; }
    case 0x22: { uint8_t lo = zfetch(), hi = zfetch();
      uint16_t a = ((uint16_t)hi << 8) | lo;
      z80_wr(a, zL()); z80_wr(a + 1, zH()); return 16; }
    case 0x36: { uint8_t v = zfetch(); z80_wr(Z80.HL, v); return 10; }  // LD (HL),n
    case 0xF9: Z80.SP = Z80.HL; return 6;                 // LD SP,HL
    case 0xEB: { uint16_t t = Z80.DE; Z80.DE = Z80.HL; Z80.HL = t; return 4; }  // EX DE,HL
    case 0xE3: { uint16_t t = zpop(); zpush(Z80.HL); Z80.HL = t; return 19; }   // EX (SP),HL (order: real hw reads then writes; equivalent)
    case 0xC1: case 0xD1: case 0xE1: case 0xF1: {          // POP
      uint16_t v = zpop();
      if (op == 0xC1) Z80.BC = v; else if (op == 0xD1) Z80.DE = v;
      else if (op == 0xE1) Z80.HL = v; else Z80.AF = v;
      return 10;
    }
    case 0xC5: case 0xD5: case 0xE5: case 0xF5:            // PUSH
      zpush(op == 0xC5 ? Z80.BC : op == 0xD5 ? Z80.DE : op == 0xE5 ? Z80.HL : Z80.AF);
      return 11;
    case 0x06: case 0x0E: case 0x16: case 0x1E:
    case 0x26: case 0x2E: case 0x3E: {                        // LD r,n
      uint8_t v = zfetch(), id = (op >> 3) & 7;
      if (id == 6) z80_wr(Z80.HL, v); else zsetreg(id, v);
      return (id == 6) ? 10 : 7;
    }
    case 0x04: case 0x0C: case 0x14: case 0x1C:
    case 0x24: case 0x2C: case 0x34: case 0x3C: {                        // INC r/(HL)
      uint8_t id = (op >> 3) & 7, v = (id == 6) ? z80_rd(Z80.HL) : zreg(id);
      z_inc8(v, &v);
      if (id == 6) z80_wr(Z80.HL, v); else zsetreg(id, v);
      return (id == 6) ? 11 : 4;
    }
    case 0x05: case 0x0D: case 0x15: case 0x1D:
    case 0x25: case 0x2D: case 0x35: case 0x3D: {                        // DEC r/(HL)
      uint8_t id = (op >> 3) & 7, v = (id == 6) ? z80_rd(Z80.HL) : zreg(id);
      z_dec8(v, &v);
      if (id == 6) z80_wr(Z80.HL, v); else zsetreg(id, v);
      return (id == 6) ? 11 : 4;
    }
    case 0x80: case 0x81: case 0x82: case 0x83:
    case 0x84: case 0x85: case 0x86: case 0x87:
    case 0x88: case 0x89: case 0x8A: case 0x8B:
    case 0x8C: case 0x8D: case 0x8E: case 0x8F:
    case 0x90: case 0x91: case 0x92: case 0x93:
    case 0x94: case 0x95: case 0x96: case 0x97:
    case 0x98: case 0x99: case 0x9A: case 0x9B:
    case 0x9C: case 0x9D: case 0x9E: case 0x9F:
    case 0xA0: case 0xA1: case 0xA2: case 0xA3:
    case 0xA4: case 0xA5: case 0xA6: case 0xA7:
    case 0xA8: case 0xA9: case 0xAA: case 0xAB:
    case 0xAC: case 0xAD: case 0xAE: case 0xAF:
    case 0xB0: case 0xB1: case 0xB2: case 0xB3:
    case 0xB4: case 0xB5: case 0xB6: case 0xB7:
    case 0xB8: case 0xB9: case 0xBA: case 0xBB:
    case 0xBC: case 0xBD: case 0xBE: case 0xBF: {              // ALU A,r/(HL)
      uint8_t id = op & 7, v = (id == 6) ? z80_rd(Z80.HL) : zreg(id);
      uint8_t grp = (op >> 3) & 7;
      if (grp == 0) z_add(v, 0);
      else if (grp == 1) z_add(v, (zF() & ZF_C) ? 1 : 0);
      else if (grp == 2) z_sub(v, 0);
      else if (grp == 3) z_sub(v, (zF() & ZF_C) ? 1 : 0);
      else if (grp == 4) { uint8_t r = zA() & v; z_logic(r, 0); zsetA(r); }
      else if (grp == 5) { uint8_t r = zA() ^ v; z_logic(r, 1); zsetA(r); }
      else if (grp == 6) { uint8_t r = zA() | v; z_logic(r, 2); zsetA(r); }
      else z_cp(v);
      return (id == 6) ? 7 : 4;
    }
    case 0xC6: case 0xCE: case 0xD6: case 0xDE:
    case 0xE6: case 0xEE: case 0xF6: case 0xFE: {          // ALU A,n
      uint8_t v = zfetch();
      if (op == 0xC6) z_add(v, 0);
      else if (op == 0xCE) z_add(v, (zF() & ZF_C) ? 1 : 0);
      else if (op == 0xD6) z_sub(v, 0);
      else if (op == 0xDE) z_sub(v, (zF() & ZF_C) ? 1 : 0);
      else if (op == 0xE6) z_logic(zA() & v, 0);
      else if (op == 0xEE) z_logic(zA() ^ v, 1);
      else if (op == 0xF6) z_logic(zA() | v, 2);
      else z_cp(v);
      if (op == 0xE6 || op == 0xEE || op == 0xF6) zsetA(op == 0xE6 ? (zA() & v) : op == 0xEE ? (zA() ^ v) : (zA() | v));
      return 7;
    }
    case 0x27: case 0x2F: case 0x37: case 0x3F:
    case 0x07: case 0x0F: case 0x17: case 0x1F: {          // misc ALU
      uint8_t a = zA(), c = (zF() & ZF_C) ? 1 : 0, f = zF();
      if (op == 0x27) { Z80.trapped = 1; Z80.trap_pc = pc; Z80.trap_op = op; return 0; }  // DAA: trap (verify need)
      else if (op == 0x2F) { zsetA(~a); f = (f & (ZF_S | ZF_Z | ZF_PV | ZF_C)) | ZF_H | ZF_N | ((~a) & (ZF_X | ZF_Y)); }
      else if (op == 0x37) { f = (f & (ZF_S | ZF_Z | ZF_PV)) | ZF_C | (a & (ZF_X | ZF_Y)); }
      else if (op == 0x3F) { f = (f & (ZF_S | ZF_Z | ZF_PV)) | ((f & ZF_C) ? 0 : ZF_C) | (a & (ZF_X | ZF_Y)); }
      else if (op == 0x07) { f = (f & (ZF_S | ZF_Z | ZF_PV)) | ((a >> 7) & 1); zsetA((a << 1) | (a >> 7)); f |= zA() & (ZF_X | ZF_Y); }
      else if (op == 0x0F) { f = (f & (ZF_S | ZF_Z | ZF_PV)) | (a & 1); zsetA((a >> 1) | (a << 7)); f |= zA() & (ZF_X | ZF_Y); }
      else if (op == 0x17) { uint8_t r = (a << 1) | c; f = (f & (ZF_S | ZF_Z | ZF_PV)) | ((a >> 7) & 1); zsetA(r); f |= r & (ZF_X | ZF_Y); }
      else { uint8_t r = (a >> 1) | (c << 7); f = (f & (ZF_S | ZF_Z | ZF_PV)) | (a & 1); zsetA(r); f |= r & (ZF_X | ZF_Y); }
      zsetF(f);
      return 4;
    }
    case 0xD3: case 0xDB:                                 // IN/OUT (n): trap (mem-mapped YM expected instead)
      Z80.trapped = 1; Z80.trap_pc = pc; Z80.trap_op = op; Z80.trap_ex = zfetch(); return 0;
    case 0xCB: {                                          // CB group
      uint8_t cb = zfetch();
      uint8_t id = cb & 7, n = (cb >> 3) & 7;
      if ((cb & 0xC0) == 0x40) {                          // BIT n,r/(HL)
        uint8_t v = (id == 6) ? z80_rd(Z80.HL) : zreg(id);
        z_bit(n, v);
        return (id == 6) ? 12 : 8;
      } else if ((cb & 0xC0) == 0x80 || (cb & 0xC0) == 0xC0) {  // RES/SET
        uint8_t v = (id == 6) ? z80_rd(Z80.HL) : zreg(id);
        if ((cb & 0xC0) == 0x80) v &= ~(1 << n);
        else v |= (1 << n);
        if (id == 6) z80_wr(Z80.HL, v); else zsetreg(id, v);
        return (id == 6) ? 15 : 8;
      } else {                                            // rotates/shifts
        uint8_t v = (id == 6) ? z80_rd(Z80.HL) : zreg(id);
        uint8_t c = (zF() & ZF_C) ? 1 : 0, r = 0, cout = 0, f = 0;
        switch (n) {
          case 0: r = (v << 1) | (v >> 7); cout = v >> 7; break;          // RLC
          case 1: r = (v >> 1) | (v << 7); cout = v & 1; break;           // RRC
          case 2: r = (v << 1) | c; cout = v >> 7; break;                // RL
          case 3: r = (v >> 1) | (c << 7); cout = v & 1; break;          // RR
          case 4: r = v << 1; cout = v >> 7; break;                      // SLA
          case 5: r = (v >> 1) | (v & 0x80); cout = v & 1; break;        // SRA
          case 6: r = (v << 1) | 1; cout = v >> 7; break;                // SLL (undoc)
          default: r = v >> 1; cout = v & 1; break;                      // SRL
        }
        if (r == 0) f |= ZF_Z;
        if (r & 0x80) f |= ZF_S;
        if (__builtin_parity(r) == 0) f |= ZF_PV;
        if (cout) f |= ZF_C;
        f |= r & (ZF_X | ZF_Y);
        if (id == 6) z80_wr(Z80.HL, r); else zsetreg(id, r);
        zsetF(f);
        return (id == 6) ? 15 : 8;
      }
    }
    case 0xED: {                                          // ED group
      uint8_t e = zfetch();
      if (e == 0x44 || e == 0x4C || e == 0x54 || e == 0x5C ||
          e == 0x64 || e == 0x6C || e == 0x74 || e == 0x7C) {  // NEG
        uint8_t a = zA();
        unsigned r = (unsigned)0 - a;
        uint8_t f = ZF_N;
        if ((r & 0xFF) == 0) f |= ZF_Z;
        if (r & 0x80) f |= ZF_S;
        if ((0 & 0xF) < ((a & 0xF) + 0)) f |= ZF_H;
        if (a != 0) f |= ZF_C;
        if (a == 0x80) f |= ZF_PV;
        f |= (r & (ZF_X | ZF_Y));
        zsetA(r & 0xFF); zsetF(f);
        return 8;
      }
      if (e == 0x45 || e == 0x4D || e == 0x55 || e == 0x5D) {  // RETN/RETI: no interrupts; treat as RET
        Z80.PC = zpop(); return 14;
      }
      if (e == 0x46 || e == 0x56 || e == 0x5E) {            // IM
        Z80.IM = (e == 0x46) ? 0 : (e == 0x56) ? 1 : 2; return 8;
      }
      if (e == 0x47) { Z80.I = zA(); return 9; }           // LD I,A
      if (e == 0x4F) { Z80.R = (zA() & 0x7F) | (Z80.R & 0x80); return 9; }  // LD R,A
      if (e == 0x57) { uint8_t v = Z80.I;                  // LD A,I
        uint8_t f = 0;
        if (v == 0) f |= ZF_Z;
        if (v & 0x80) f |= ZF_S;
        if (Z80.IFF2) f |= ZF_PV;
        f |= v & (ZF_X | ZF_Y);
        zsetA(v); zsetF(f); return 9; }
      if (e == 0x5F) { uint8_t v = Z80.R;                  // LD A,R
        uint8_t f = 0;
        if (v == 0) f |= ZF_Z;
        if (v & 0x80) f |= ZF_S;
        if (Z80.IFF2) f |= ZF_PV;
        f |= v & (ZF_X | ZF_Y);
        zsetA(v); zsetF(f); return 9; }
      if (e == 0x42 || e == 0x4A || e == 0x52 || e == 0x5A ||
          e == 0x62 || e == 0x6A || e == 0x72 || e == 0x7A) {  // SBC/ADC HL,rp
        uint16_t v = (e == 0x42 || e == 0x4A) ? Z80.BC : (e == 0x52 || e == 0x5A) ? Z80.DE :
                     (e == 0x62 || e == 0x6A) ? Z80.HL : Z80.SP;
        if ((e & 0x08) == 0) z_sbc16(v); else z_adc16(v);
        return 15;
      }
      if (e == 0x43 || e == 0x53 || e == 0x63 || e == 0x73) {  // LD (nn),rp
        uint8_t lo = zfetch(), hi = zfetch();
        uint16_t a = ((uint16_t)hi << 8) | lo;
        uint16_t v = (e == 0x43) ? Z80.BC : (e == 0x53) ? Z80.DE : (e == 0x63) ? Z80.HL : Z80.SP;
        z80_wr(a, v & 0xFF); z80_wr(a + 1, v >> 8); return 20;
      }
      if (e == 0x4B || e == 0x5B || e == 0x6B || e == 0x7B) {  // LD rp,(nn)
        uint8_t lo = zfetch(), hi = zfetch();
        uint16_t a = ((uint16_t)hi << 8) | lo;
        uint16_t v = ((uint16_t)z80_rd(a + 1) << 8) | z80_rd(a);
        if (e == 0x4B) Z80.BC = v; else if (e == 0x5B) Z80.DE = v;
        else if (e == 0x6B) Z80.HL = v; else Z80.SP = v;
        return 20;
      }
      if (e == 0xA0 || e == 0xA8) {                        // LDI/LDD
        uint8_t v = z80_rd(Z80.HL);
        z80_wr(Z80.DE, v);
        if (e == 0xA0) { Z80.HL++; Z80.DE++; } else { Z80.HL--; Z80.DE--; }
        Z80.BC--;
        uint8_t f = zF() & (ZF_S | ZF_Z | ZF_C);
        if (Z80.BC != 0) f |= ZF_PV;
        f |= ((zA() + v) & (ZF_X | ZF_Y));
        zsetF(f);
        return 16;
      }
      if (e == 0xA1 || e == 0xB1) {                        // CPI/CPIR
        uint8_t v = z80_rd(Z80.HL);
        uint8_t a = zA();
        unsigned r = (unsigned)a - v;
        uint8_t f = (zF() & ZF_C) | ZF_N;
        if ((r & 0xFF) == 0) f |= ZF_Z;
        if (r & 0x80) f |= ZF_S;
        if ((a & 0xF) < (v & 0xF)) f |= ZF_H;
        Z80.HL++;
        Z80.BC--;
        if (Z80.BC != 0) f |= ZF_PV;
        f |= (r & (ZF_X | ZF_Y));
        zsetF(f);
        if (e == 0xB1 && Z80.BC != 0 && (r & 0xFF) != 0) { Z80.PC = pc; return 21; }
        return 16;
      }
      Z80.trapped = 1; Z80.trap_pc = pc; Z80.trap_op = 0xED; Z80.trap_ex = e;
      return 0;
    }
    case 0xDD: case 0xFD: {                                // IX/IY group
      uint16_t *ix = (op == 0xDD) ? &Z80.IX : &Z80.IY;
      uint8_t p = zfetch();
      const char *rn = (op == 0xDD) ? "IX" : "IY";
      (void)rn;
      if (p == 0x21) { uint8_t lo = zfetch(), hi = zfetch(); *ix = ((uint16_t)hi << 8) | lo; return 14; }
      if (p == 0x2A) { uint8_t lo = zfetch(), hi = zfetch();
        uint16_t a = ((uint16_t)hi << 8) | lo;
        *ix = ((uint16_t)z80_rd(a + 1) << 8) | z80_rd(a); return 20; }
      if (p == 0x22) { uint8_t lo = zfetch(), hi = zfetch();
        uint16_t a = ((uint16_t)hi << 8) | lo;
        z80_wr(a, *ix & 0xFF); z80_wr(a + 1, *ix >> 8); return 20; }
      if (p == 0xE9) { Z80.PC = *ix; return 8; }
      if (p == 0xF9) { Z80.SP = *ix; return 10; }
      if (p == 0xE5) { zpush(*ix); return 15; }
      if (p == 0xE1) { *ix = zpop(); return 14; }
      if (p == 0xE3) { uint16_t t = zpop(); zpush(*ix); *ix = t; return 23; }
      if (p == 0x23) { (*ix)++; return 10; }
      if (p == 0x2B) { (*ix)--; return 10; }
      if (p == 0x09 || p == 0x19 || p == 0x29 || p == 0x39) {
        z_add16(ix, p == 0x09 ? Z80.BC : p == 0x19 ? Z80.DE : p == 0x29 ? *ix : Z80.SP);
        return 15;
      }
      if (p == 0x36) { int8_t d = (int8_t)zfetch(); uint8_t v = zfetch(); z80_wr(*ix + d, v); return 19; }
      if ((p & 0xC0) == 0x40 && p != 0x76) {               // LD with IXh/IXl or (IX+d)
        uint8_t dst = (p >> 3) & 7, src = p & 7;
        if (src == 6 || dst == 6) {                          // (IX+d) form
          int8_t d = (int8_t)zfetch();
          if (dst == 6) {
            uint8_t v = (src == 4) ? (*ix >> 8) : (src == 5) ? (*ix & 0xFF) : zreg(src);
            z80_wr(*ix + d, v);
          } else {
            uint8_t v = z80_rd(*ix + d);
            if (dst == 4) zsetixreg(ix, 4, v);
            else if (dst == 5) zsetixreg(ix, 5, v);
            else zsetreg(dst, v);
          }
          return 19;
        }
        uint8_t v = 0;
        if (src == 4) v = *ix >> 8;
        else if (src == 5) v = *ix & 0xFF;
        else v = zreg(src);
        if (dst == 6) z80_wr(Z80.HL, v);
        else if (dst == 4) zsetixreg(ix, 4, v);
        else if (dst == 5) zsetixreg(ix, 5, v);
        else zsetreg(dst, v);
        return ((src == 6 || dst == 6) ? 11 : 8);
      }
      if ((p & 0xC7) == 0x04 || (p & 0xC7) == 0x05) {      // INC/DEC incl IXh/IXl
        uint8_t id = (p >> 3) & 7, v = 0;
        int isinc = ((p & 7) == 4);
        if (id == 6) v = z80_rd(Z80.HL);
        else if (id == 4 || id == 5) v = zixreg(*ix, id);
        else v = zreg(id);
        if (isinc) z_inc8(v, &v); else z_dec8(v, &v);
        if (id == 6) z80_wr(Z80.HL, v);
        else if (id == 4 || id == 5) zsetixreg(ix, id, v);
        else zsetreg(id, v);
        return (id == 6) ? 11 : 8;
      }
      if (p == 0x34 || p == 0x35) {                        // INC/DEC (IX+d)
        int8_t d = (int8_t)zfetch();
        uint8_t v = z80_rd(*ix + d);
        if (p == 0x34) z_inc8(v, &v); else z_dec8(v, &v);
        z80_wr(*ix + d, v);
        return 23;
      }
      if ((p & 0xF8) == 0x80 || (p & 0xF8) == 0x88 ||
          (p & 0xF8) == 0x90 || (p & 0xF8) == 0x98 ||
          (p & 0xF8) == 0xA0 || (p & 0xF8) == 0xA8 ||
          (p & 0xF8) == 0xB0 || (p & 0xF8) == 0xB8) {      // ALU A,(IX+d)
        int8_t d = (int8_t)zfetch();
        uint8_t v = z80_rd(*ix + d);
        if ((p & 0xF8) == 0x80) z_add(v, 0);
        else if ((p & 0xF8) == 0x88) z_add(v, (zF() & ZF_C) ? 1 : 0);
        else if ((p & 0xF8) == 0x90) z_sub(v, 0);
        else if ((p & 0xF8) == 0x98) z_sub(v, (zF() & ZF_C) ? 1 : 0);
        else if ((p & 0xF8) == 0xA0) { uint8_t r = zA() & v; z_logic(r, 0); zsetA(r); }
        else if ((p & 0xF8) == 0xA8) { uint8_t r = zA() ^ v; z_logic(r, 1); zsetA(r); }
        else if ((p & 0xF8) == 0xB0) { uint8_t r = zA() | v; z_logic(r, 2); zsetA(r); }
        else z_cp(v);
        return 19;
      }
      if (((p & 0xF8) == 0x80 || (p & 0xF8) == 0x88 ||
          (p & 0xF8) == 0x90 || (p & 0xF8) == 0x98 ||
          (p & 0xF8) == 0xA0 || (p & 0xF8) == 0xA8 ||
          (p & 0xF8) == 0xB0 || (p & 0xF8) == 0xB8) &&
          ((p & 7) == 4 || (p & 7) == 5)) {      // ALU A,IXh/IXl
        uint8_t v = (((p & 7) == 4)) ? (*ix >> 8) : (*ix & 0xFF);
        if ((p & 0xF8) == 0x80) z_add(v, 0);
        else if ((p & 0xF8) == 0x88) z_add(v, (zF() & ZF_C) ? 1 : 0);
        else if ((p & 0xF8) == 0x90) z_sub(v, 0);
        else if ((p & 0xF8) == 0x98) z_sub(v, (zF() & ZF_C) ? 1 : 0);
        else if ((p & 0xF8) == 0xA0) { uint8_t r = zA() & v; z_logic(r, 0); zsetA(r); }
        else if ((p & 0xF8) == 0xA8) { uint8_t r = zA() ^ v; z_logic(r, 1); zsetA(r); }
        else if ((p & 0xF8) == 0xB0) { uint8_t r = zA() | v; z_logic(r, 2); zsetA(r); }
        else z_cp(v);
        return 8;
      }
      if (p == 0xCB) {                                    // DD CB d op
        int8_t d = (int8_t)zfetch();
        uint8_t cb = zfetch();
        uint8_t id = cb & 7, n = (cb >> 3) & 7;
        uint16_t a = *ix + d;
        if ((cb & 0xC0) == 0x40) { z_bit(n, z80_rd(a)); return 23; }
        uint8_t v = (id == 6) ? z80_rd(a) :
          (id == 4) ? (*ix >> 8) : (id == 5) ? (*ix & 0xFF) : zreg(id);
        if ((cb & 0xC0) == 0x80) v &= ~(1 << n);
        else v |= (1 << n);
        z80_wr(a, v);
        if (id != 6) {
          if (id == 4) zsetixreg(ix, 4, v);
          else if (id == 5) zsetixreg(ix, 5, v);
          else zsetreg(id, v);
        }
        return 23;
      }
      Z80.trapped = 1; Z80.trap_pc = pc; Z80.trap_op = op; Z80.trap_ex = p;
      return 0;
    } // end DD/FD
    default: {
      Z80.trapped = 1; Z80.trap_pc = pc; Z80.trap_op = op; Z80.trap_ex = 0xFF;
      return 0;
    }
  }
  Z80.trapped = 1; Z80.trap_pc = pc; Z80.trap_op = 0xFE;
  return 0;
}

// ---- run / sync ----
static void z80_reset_regs(void) {
  Z80.AF = 0; Z80.BC = 0; Z80.DE = 0; Z80.HL = 0;
  Z80.IX = 0; Z80.IY = 0; Z80.SP = 0; Z80.PC = 0;
  Z80.R = 0; Z80.I = 0; Z80.IFF1 = 0; Z80.IFF2 = 0; Z80.IM = 0;
  Z80.trapped = 0;
}
static void z80_run(long budget) {
  if (Z80.reset_held || Z80.bus_held || !Z80.started || Z80.trapped) return;
  while (budget > 0 && !Z80.trapped) {
    int c = z80_step();
    if (c <= 0) break;
    budget -= c;
    Z80.cycles += c;
  }
}
static void z80_resync(void) {
  Z80.last_mclk = pump_mclk();
}
static void z80_catchup(void) {
  long m = pump_mclk();
  long d = m - Z80.last_mclk;
  Z80.last_mclk = m;
  if (d <= 0) return;
  if (Z80.reset_held || Z80.bus_held || !Z80.started || Z80.trapped) return;
  // 68K 7.670454MHz (mclk = 7 per 68K cycle here) vs Z80 3.579545MHz
  long b = (long)(d * 0.066651);
  if (b <= 0) b = 1;
  z80_run(b);
}
static void __attribute__((unused)) z80_report_trap(void) {
  if (!Z80.trapped) return;
  if (!pump_t217) pump_t217 = fopen("z80trap.log", "w");
  if (pump_t217) fprintf(pump_t217, "trap pc=%04X op=%02X ex=%02X cyc=%ld steps=%lu ym=%lu\n",
    Z80.trap_pc, Z80.trap_op, Z80.trap_ex, Z80.cycles, Z80.steps, Z80.ym_writes);
}

#endif