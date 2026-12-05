
#include "cpu.h"
#include <inttypes.h>

uint8_t vdp_regs[24];
uint8_t vdp_vram[65536];
uint16_t vdp_cram[64];
uint16_t vdp_vsram[64];
uint32_t vdp_addr = 0;
uint8_t vdp_cd = 0;
int vdp_pending = 0;
uint32_t vdp_addr_latch = 0;
long vdp_frames = 0;
long vdp_dump_at = -1;
long vdp_n_ctrl = 0, vdp_n_datawr = 0, vdp_n_datard = 0, vdp_n_dma = 0;
long vdp_dma_dest[16] = {0};
uint32_t vdp_status(void) {
  unsigned long long s = vdp_steps();
  unsigned long long line = (s / 2001) % 262;
  unsigned long long slot = s % 2001;
  uint32_t st = 0x200;
  if (line >= 224) st |= 8;
  if (slot >= 1700) st |= 4;
  return st;
}
long vdp_n_irq = 0;
static uint32_t last_ctrl_pc[8] = {0,0,0,0,0,0,0,0};
static uint16_t last_ctrl_val[8];
static long last_ctrl_frame[8];
static int last_ctrl_idx = 0;

static void vdp_word_to_vram(uint32_t a, uint16_t v) {
  a &= 0xFFFF;
  vdp_vram[a] = (uint8_t)(v >> 8);
  vdp_vram[a ^ 1] = (uint8_t)v;
}
static uint16_t vdp_word_from_vram(uint32_t a) {
  a &= 0xFFFF;
  return (uint16_t)(((uint16_t)vdp_vram[a] << 8) | vdp_vram[a ^ 1]);
}
uint32_t vdp_bus_read16(uint32_t a) {
  a &= 0xFFFFFF;
  if (a == 0xC00000) return vdp_data_read();
  if (a == 0xC00004) return vdp_status();
  if ((a & 0xFFFFFE) == 0xA10000) return 0xA0A0;
  if (a >= 0xA00000 && a < 0xFF0000) return 0;
  return ((uint32_t)mem[a] << 8) | mem[a + 1];
}
static FILE *vdp_log_fp = 0;
static void vdp_log_open(void) {
  if (!vdp_log_fp) vdp_log_fp = fopen("/data/data/com.termux/files/home/storage/AiAgent/mutant-league/scratch/vdplog.txt", "w");
}
static int vdp_log_win(void) { return vdp_frames >= 2350 && vdp_frames <= 2450; }
static void vdp_dma(void) {
  uint8_t t = (uint8_t)(vdp_regs[23] & 0xC0);
  uint32_t n = ((uint32_t)vdp_regs[20] << 8) | vdp_regs[19];
  if (!n) n = 65536;
  if (t == 0x80) return;
  if (t == 0xC0) {
    uint32_t src = ((uint32_t)vdp_regs[22] << 8) | vdp_regs[21];
    for (uint32_t i = 0; i < n; i++) {
      vdp_vram[(vdp_addr ^ 1) & 0xFFFF] = vdp_vram[(src ^ 1) & 0xFFFF];
      vdp_addr += vdp_regs[15];
      src = (src + 1) & 0xFFFF;
    }
    vdp_regs[21] = (uint8_t)src;
    vdp_regs[22] = (uint8_t)(src >> 8);
  } else {
    uint32_t srcw = (uint32_t)vdp_regs[23] << 16 | (uint32_t)vdp_regs[22] << 8 | vdp_regs[21];
    for (uint32_t i = 0; i < n; i++) {
      uint16_t wv = (uint16_t)vdp_bus_read16(srcw * 2);
      switch (vdp_cd & 0xF) {
        case 3: vdp_cram[(vdp_addr / 2) & 63] = wv; break;
        case 5: vdp_vsram[(vdp_addr / 2) & 63] = wv; break;
        default: vdp_word_to_vram(vdp_addr, wv); break;
      }
      vdp_addr += vdp_regs[15];
      srcw = (srcw + 1) & 0xFFFFFF;
    }
    uint32_t l = (uint32_t)vdp_regs[21] + n;
    vdp_regs[21] = (uint8_t)l;
    vdp_regs[22] = (uint8_t)(vdp_regs[22] + (l >> 8));
  }
  vdp_regs[19] = 0;
  vdp_regs[20] = 0;
  vdp_dma_dest[vdp_cd & 0xF]++;
  vdp_cd &= 0xF;
  vdp_n_dma++;
  if (vdp_log_win()) { vdp_log_open(); if (vdp_log_fp) fprintf(vdp_log_fp, "f=%ld DMA t=%02x cd=%02x addr=%06x len=%d\n", vdp_frames, t, vdp_cd, (unsigned)vdp_addr, n); }
}
void vdp_control_write(uint16_t v) {
  vdp_n_ctrl++;
  if (vdp_log_win()) { vdp_log_open(); if (vdp_log_fp) fprintf(vdp_log_fp, "f=%ld ctl pc=%06x v=%04x\n", vdp_frames, cpu.pc & 0xFFFFFF, v); }
  last_ctrl_pc[last_ctrl_idx] = cpu.pc & 0xFFFFFF;
  last_ctrl_val[last_ctrl_idx] = v;
  last_ctrl_frame[last_ctrl_idx] = vdp_frames;
  last_ctrl_idx = (last_ctrl_idx + 1) & 7;
  if (!vdp_pending) {
    vdp_addr = vdp_addr_latch | (v & 0x3FFF);
    vdp_cd = (uint8_t)((vdp_cd & 0x3C) | (v >> 14));
    if ((v & 0xC000) == 0x8000) {
      uint32_t r = (v >> 8) & 0x1F;
      if (r < 24) vdp_regs[r] = (uint8_t)v;
    } else vdp_pending = 1;
  } else {
    vdp_addr = (vdp_addr & 0x3FFF) | (((uint32_t)v << 14) & 0x1C000);
    if (vdp_regs[1] & 0x10) vdp_cd = (uint8_t)((vdp_cd & 0x3) | (((v >> 2) & ~0x3) & 0xFF));
    else vdp_cd = (uint8_t)((vdp_cd & 0x23) | (((v >> 2) & ~0x23) & 0xFF));
    vdp_pending = 0;
    if (vdp_cd & 0x20) vdp_dma();
  }
}
void vdp_data_write(uint16_t v) {
  vdp_n_datawr++;
  if (vdp_log_win()) { vdp_log_open(); if (vdp_log_fp) fprintf(vdp_log_fp, "f=%ld dat pc=%06x v=%04x\n", vdp_frames, cpu.pc & 0xFFFFFF, v); }
  if ((vdp_cd & 0x20) && ((vdp_regs[23] & 0xC0) == 0x80)) {
    uint32_t n = ((uint32_t)vdp_regs[20] << 8) | vdp_regs[19];
    if (!n) n = 65536;
    vdp_word_to_vram(vdp_addr, v);
    vdp_addr += vdp_regs[15];
    for (uint32_t i = 0; i < n; i++) {
      vdp_vram[(vdp_addr ^ 1) & 0xFFFF] = (uint8_t)(v >> 8);
      vdp_addr += vdp_regs[15];
    }
    vdp_regs[19] = 0;
    vdp_regs[20] = 0;
    uint32_t l = (uint32_t)vdp_regs[21] + n;
    vdp_regs[21] = (uint8_t)l;
    vdp_regs[22] = (uint8_t)(vdp_regs[22] + (l >> 8));
    vdp_cd &= 0xF;
    vdp_n_dma++;
    return;
  }
  switch (vdp_cd & 0xF) {
    case 1: vdp_word_to_vram(vdp_addr, v); break;
    case 3: vdp_cram[(vdp_addr / 2) & 63] = v; break;
    case 5: vdp_vsram[(vdp_addr / 2) & 63] = v; break;
    default: break;
  }
  vdp_addr += vdp_regs[15];
}
uint16_t vdp_data_read(void) {
  vdp_n_datard++;
  uint16_t v = 0;
  switch (vdp_cd & 0xF) {
    case 0: v = vdp_word_from_vram(vdp_addr); break;
    case 8: v = (uint16_t)(vdp_cram[(vdp_addr / 2) & 63] & 0xEEE); break;
    case 4: v = vdp_vsram[(vdp_addr / 2) & 63]; break;
    default: break;
  }
  vdp_addr += vdp_regs[15];
  return v;
}
static void vdp_w32(FILE *f, uint32_t v) {
  uint8_t b[4];
  b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24);
  fwrite(b, 1, 4, f);
}
void vdp_dump_sites(void) {
  int i;
  for (i = 0; i < 8; i++) printf("lastctrl[%d] f=%ld pc=%06x v=%04x\n", i, last_ctrl_frame[i], last_ctrl_pc[i], last_ctrl_val[i]);
  printf("irq=%ld\n", vdp_n_irq);
  { int q; for (q = 0; q < 16; q++) if (vdp_dma_dest[q]) printf("dmadest[%d]=%ld\n", q, vdp_dma_dest[q]); }
}
void vdp_dump(const char *path) {
  FILE *f = fopen(path, "wb");
  if (!f) return;
  fwrite("KITVDMP1", 1, 8, f);
  vdp_w32(f, 65536);
  vdp_w32(f, 64);
  vdp_w32(f, 64);
  vdp_w32(f, 24);
  fwrite(vdp_vram, 1, 65536, f);
  for (int i = 0; i < 64; i++) {
    uint8_t b[2];
    b[0] = (uint8_t)vdp_cram[i]; b[1] = (uint8_t)(vdp_cram[i] >> 8);
    fwrite(b, 1, 2, f);
  }
  for (int i = 0; i < 64; i++) {
    uint8_t b[2];
    b[0] = (uint8_t)vdp_vsram[i]; b[1] = (uint8_t)(vdp_vsram[i] >> 8);
    fwrite(b, 1, 2, f);
  }
  fwrite(vdp_regs, 1, 24, f);
  fclose(f);
}
void ram_dump(long fr) {
  char p[256];
  sprintf(p, "/data/data/com.termux/files/home/storage/AiAgent/mutant-league/scratch/ram-f%ld.bin", fr);
  FILE *f = fopen(p, "wb");
  if (f) { fwrite(mem + 0xFF0000, 1, 65536, f); fclose(f); }
}
void vdp_on_frame(void) {
  vdp_frames++;
  sound_frame();
  io_script_frame(vdp_frames);
  vdp_n_irq++;
  if (vdp_frames % 100 == 0)
    printf("frame=%ld steps=%llu pc=%06x ctrl=%ld datawr=%ld dma=%ld\n", vdp_frames, (unsigned long long)vdp_steps(), cpu.pc & 0xFFFFFF, vdp_n_ctrl, vdp_n_datawr, vdp_n_dma);

  if (vdp_dump_at == -2) {
    if (vdp_frames % 100 == 0 && vdp_frames <= 6000 && vdp_frames >= 2300) {
      char p[256];
      sprintf(p, "/data/data/com.termux/files/home/storage/AiAgent/mutant-league/scratch/vdp-f%ld.vdm", vdp_frames);
      vdp_dump(p); ram_dump(vdp_frames);
    }
  } else if (vdp_frames == vdp_dump_at) {
    vdp_dump("/data/data/com.termux/files/home/storage/AiAgent/mutant-league/scratch/vdp-ours.vdm");
  }
}
