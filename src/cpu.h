#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t d[8], a[8]; uint32_t pc; uint32_t sr; } cpu_t;

extern uint8_t *mem;
extern unsigned long long vdp_steps(void);
extern cpu_t cpu;
extern uint64_t steps;
extern int trace_on;
extern FILE *trace_fp;

uint16_t vdp_data_read(void);
uint32_t vdp_status(void);
void vdp_data_write(uint16_t v);
void vdp_control_write(uint16_t v);
void vdp_on_frame(void);
void vdp_dump_sites(void);
void io_data_write(int p, uint8_t v);
void io_control_write(int p, uint8_t v);
uint8_t io_data_read(int p);
uint8_t io_control_read(int p);
void io_script_load(const char *path);
void sound_init(void);
void sound_frame(void);
uint8_t sound_z80_read(uint32_t loc);
void sound_z80_write(uint32_t loc, uint8_t v);
uint8_t sound_busreq_read(void);
void sound_busreq_write(uint8_t v);
uint8_t sound_reset_read(void);
void sound_reset_write(uint8_t v);
void io_script_frame(long frame);
extern long vdp_frames;
extern long vdp_dump_at;
extern long vdp_n_ctrl, vdp_n_datawr, vdp_n_datard, vdp_n_dma;

static inline uint32_t mread8(uint32_t a) {
  a &= 0xFFFFFF;
  if ((a & 0xFFFFFE) == 0xA10000) return 0xA0; // version reg (both bytes)
  if (a == 0xA10002 || a == 0xA10003) return io_data_read(0);
  if (a == 0xA10004 || a == 0xA10005) return io_data_read(1);
  if (a == 0xA10006 || a == 0xA10007) return io_data_read(2);
  if (a == 0xA10008 || a == 0xA10009) return io_control_read(0);
  if (a == 0xA1000A || a == 0xA1000B) return io_control_read(1);
  if (a == 0xA1000C || a == 0xA1000D) return io_control_read(2);
  if (a >= 0xC00000 && a < 0xC00008) { uint32_t w; if ((a & 7) < 4) w = vdp_data_read(); else w = vdp_status(); return (a & 1) ? (w & 0xFF) : ((w >> 8) & 0xFF); }
  if (a >= 0xC00008 && a < 0xC00020) return 0; // HV/PSG/test: PSG discarded (muted timing model), HV open
  if ((a & 0xFFFFFE) == 0xA11100) return sound_busreq_read();
  if ((a & 0xFFFFFE) == 0xA11200) return sound_reset_read();
  if (a >= 0xA00000 && a < 0xA10000) return sound_z80_read(a & 0xFFFF);
  if (a >= 0xA10000 && a < 0xFF0000) return 0;
  return mem[a];
}
static inline uint32_t mread16(uint32_t a) {
  a &= 0xFFFFFF;
  if (a >= 0xC00000 && a < 0xC00008) {
    if ((a & 7) < 4) return vdp_data_read();
    return vdp_status();
  }
  if ((a & 0xFFFFFE) == 0xA11100) return ((uint32_t)sound_busreq_read() << 8) | 0xFF;
  if ((a & 0xFFFFFE) == 0xA11200) return ((uint32_t)sound_reset_read() << 8) | 0xFF;
  if (a >= 0xA10000 && a <= 0xA1000F) return ((uint32_t)mread8(a) << 8) | mread8(a + 1);
  if (a >= 0xA00000 && a < 0xA10000) return ((uint32_t)sound_z80_read(a & 0xFFFF) << 8) | sound_z80_read((a + 1) & 0xFFFF);
  if (a >= 0xA10000 && a < 0xFF0000) return 0;
  return ((uint32_t)mem[a] << 8) | mem[a + 1];
}
static inline uint32_t mread32(uint32_t a) {
  return (mread16(a) << 16) | mread16(a + 2);
}
static inline void mwrite8(uint32_t a, uint32_t v) {
  a &= 0xFFFFFF;
  if (a < 0x200000) return;
  if (a == 0xA10002 || a == 0xA10003) { io_data_write(0, (uint8_t)v); return; }
  if (a == 0xA10004 || a == 0xA10005) { io_data_write(1, (uint8_t)v); return; }
  if (a == 0xA10006 || a == 0xA10007) { io_data_write(2, (uint8_t)v); return; }
  if (a == 0xA10008 || a == 0xA10009) { io_control_write(0, (uint8_t)v); return; }
  if (a == 0xA1000A || a == 0xA1000B) { io_control_write(1, (uint8_t)v); return; }
  if (a == 0xA1000C || a == 0xA1000D) { io_control_write(2, (uint8_t)v); return; }
  if (a >= 0xC00000 && a < 0xC00008) { uint16_t w = ((uint16_t)v << 8) | (v & 0xFF); if ((a & 7) < 4) vdp_data_write(w); else vdp_control_write(w); return; }
  if (a >= 0xC00008 && a < 0xC00020) return; // HV/PSG/test: PSG discarded (muted timing model)
  if ((a & 0xFFFFFE) == 0xA11100) { sound_busreq_write((uint8_t)v); return; }
  if ((a & 0xFFFFFE) == 0xA11200) { sound_reset_write((uint8_t)v); return; }
  if (a >= 0xA00000 && a < 0xA10000) { sound_z80_write(a & 0xFFFF, (uint8_t)v); return; }
  if (a >= 0xA10000 && a < 0xFF0000) return;
  mem[a] = v & 0xFF;
}
static inline void mwrite16(uint32_t a, uint32_t v) {
  a &= 0xFFFFFF;
  if (a < 0x200000) return;
  if (a >= 0xC00000 && a < 0xC00008) { if ((a & 7) < 4) vdp_data_write((uint16_t)v); else vdp_control_write((uint16_t)v); return; }
  if ((a & 0xFFFFFE) == 0xA11100) { sound_busreq_write((uint8_t)(v >> 8)); return; }
  if ((a & 0xFFFFFE) == 0xA11200) { sound_reset_write((uint8_t)(v >> 8)); return; }
  if (a >= 0xA10000 && a <= 0xA1000F) { mwrite8(a, v >> 8); mwrite8(a + 1, v); return; }
  if (a >= 0xA00000 && a < 0xA10000) { sound_z80_write(a & 0xFFFF, (uint8_t)(v >> 8)); sound_z80_write((a + 1) & 0xFFFF, (uint8_t)v); return; }
  if (a >= 0xA10000 && a < 0xFF0000) return;
  mem[a] = (v >> 8) & 0xFF; mem[a + 1] = v & 0xFF;
}
static inline void mwrite32(uint32_t a, uint32_t v) {
  mwrite16(a, v >> 16); mwrite16(a + 2, v);
}

static inline uint32_t get_sr(void) { return cpu.sr; }
static inline void set_sr(uint32_t v) { cpu.sr = v; }
static inline int flag(char f) {
  switch (f) {
    case 88: return (cpu.sr >> 4) & 1;
    case 78: return (cpu.sr >> 3) & 1;
    case 90: return (cpu.sr >> 2) & 1;
    case 86: return (cpu.sr >> 1) & 1;
    default: return cpu.sr & 1;
  }
}
static inline void set_f(char f, int v) {
  uint32_t b = f == 88 ? 16 : f == 78 ? 8 : f == 90 ? 4 : f == 86 ? 2 : 1;
  if (v) cpu.sr |= b; else cpu.sr &= ~b;
}
static inline void set_nz(uint32_t v, int sz) {
  uint32_t msb = sz == 4 ? 0x80000000u : sz == 2 ? 0x8000u : 0x80u;
  uint32_t mask = sz == 4 ? 0xFFFFFFFFu : sz == 2 ? 0xFFFFu : 0xFFu;
  set_f(78, (v & msb) != 0);
  set_f(90, (v & mask) == 0);
}
static inline void do_add(uint32_t a, uint32_t b, int sz, uint32_t *out) {
  uint32_t mask = sz == 4 ? 0xFFFFFFFFu : sz == 2 ? 0xFFFFu : 0xFFu;
  uint32_t msb = sz == 4 ? 0x80000000u : sz == 2 ? 0x8000u : 0x80u;
  a &= mask; b &= mask;
  uint32_t r = (a + b) & mask;
  uint64_t w = (uint64_t)a + (uint64_t)b;
  int c = (w >> (sz * 8)) & 1;
  set_f(88, c);
  set_f(67, c);
  set_f(86, ((~(a ^ b)) & (a ^ r) & msb) != 0);
  set_nz(r, sz);
  *out = r;
}
static inline void do_sub(uint32_t a, uint32_t b, int sz, uint32_t *out) {
  uint32_t mask = sz == 4 ? 0xFFFFFFFFu : sz == 2 ? 0xFFFFu : 0xFFu;
  uint32_t msb = sz == 4 ? 0x80000000u : sz == 2 ? 0x8000u : 0x80u;
  a &= mask; b &= mask;
  uint32_t r = (a - b) & mask;
  int c = (a < b) ? 1 : 0;
  set_f(88, c);
  set_f(67, c);
  set_f(86, (((a ^ b)) & (a ^ r) & msb) != 0);
  set_nz(r, sz);
  *out = r;
}
static inline int cond_true(int c) {
  int n = flag(78), z = flag(90), v = flag(86), cc = flag(67);
  switch (c) {
    case 0: return 1; case 1: return 0;
    case 2: return !cc && !z; case 3: return cc || z;
    case 4: return !cc; case 5: return cc;
    case 6: return !z; case 7: return z;
    case 8: return !v; case 9: return v;
    case 10: return !n; case 11: return n;
    case 12: return (n == v); case 13: return (n != v);
    case 14: return (n == v) && !z; default: return (n != v) || z;
  }
}
