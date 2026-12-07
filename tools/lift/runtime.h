#ifndef MLH_RUNTIME_H
#define MLH_RUNTIME_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
// Explicit 68k CPU state (static lift, portable C). Field names match interp cpu (d/a/sr) via macros.
typedef struct { uint32_t D[8]; uint32_t A[8]; uint32_t PC; uint16_t SR; long cycles; } cpu_t;
extern cpu_t cpu;
extern uint8_t *MEM;
// ---- Headless bus pump v26 (L2): VDP/IO/Z80 stubs + vblank scheduler ----
// Disabled by default (fixtures/sweep/parity see MEM semantics on bus range,
// exactly as before). Enabled by the boot driver for headless N-frame runs.
// Model notes: VDP status bit3 = pure vblank (no hblank flicker; revisit for
// alignment), bit1 DMA busy = 0 (instant DMA), FIFO empty = 1, VINT pending
// set on frame entry + cleared by status read (like sprite flags), high bits 0
// (open bus unmodeled), PAL bit 0 (USA ROM). Data-port writes dropped + counted;
// data-port reads return 0 + counted (backing VRAM arrives iff counter fires).
// Pads idle (no buttons, TH echoed). Z80 muted (driver upload buffered).
// Vblank delivery is IPL-gated: vblank sets a pending latch, handler runs only when ((SR>>8)&7) < 6 (reset/checksum parks at IPL 7 with SR=2700; ungated delivery runs the handler mid-checksum and diverges from hardware).
#include <setjmp.h>
static int pump_enabled = 0;
static void (*pump_vblank_fn)(void) = 0;
static long pump_frame = 0;
static long pump_frame_limit = 0;
static int pump_depth = 0;
static unsigned long pump_ops = 0;
static jmp_buf pump_jb;
static int pump_jb_set = 1;
static uint32_t cpu_usp = 0;
#define PUMP_MCLK_LINE 3420L
#define PUMP_MCLK_NLINES 262L
#define PUMP_MCLK_FRAME (PUMP_MCLK_LINE*PUMP_MCLK_NLINES)
#define PUMP_MCLK_VINT (PUMP_MCLK_LINE*224L)
#define PUMP_VDP_COST 0L
#define PUMP_DMA_MCLK_PER_WORD 32L
static uint16_t vdp_reg[32];
static uint32_t vdp_addr;
static uint8_t vdp_cd;
static int vdp_pending;
static int vint_pending = 0;
static long vint_acked_frame = -1;
static int vint_enabled = 0;
static long dma_busy_until_mclk = 0;
static int dma_len_recent = 0;
static uint8_t pump_z80[0x2000];
static uint8_t io_ctrl[8];
static uint8_t io_th[8];
/* Replay v1 pad state (1=pressed), mirrors BlastEm port->input. p==3 EXT stays idle.
   6-button TH-counter model, exact port of BlastEm io.c (GAMEPAD6 data-write arm + read).
   TH_TIMEOUT 56000 in 68k cycles; costs fitted 1:1 so the fork timebase carries over.
   Slow-rise omitted by construction: game holds control bit6=output from boot,
   so TH is always driven (fork slow_rise_start[6] stays CYCLE_NEVER).
   Control-write arm skipped: game only writes 0x40/0x43/0x7F (bit6 stays output). */
#define PUMP_PAD_TIMEOUT 56000L
#ifdef PUMP_IO_LOG
static FILE *pump_io_fp = 0;
static inline void pump_io_log(const char *op, unsigned q, unsigned v, unsigned th, int cnt){
  if(!pump_io_fp){ pump_io_fp = fopen("io.log", "w"); }
  if(!pump_io_fp) return;
  fprintf(pump_io_fp, "%s p=%u v=%02x th=%u cnt=%d cyc=%ld f=%ld", op, q, v & 0xFF, (th >> 6) & 1, cnt, cpu.cycles, pump_frame); fputc(10, pump_io_fp);
}
#else
#define pump_io_log(op,q,v,th,cnt) do{}while(0)
#endif
static uint8_t pump_pad_th0[2] = {0,0};
static uint8_t pump_pad_th1[2] = {0,0};
static int pump_pad_cnt[2] = {0,0};
static long pump_pad_timeout[2] = {0,0};
static inline void pump_pad_set(int port, uint8_t th0, uint8_t th1){
  if(port >= 0 && port < 2){ pump_pad_th0[port] = th0; pump_pad_th1[port] = th1; }
}
static inline void pump_pad_data_wr(unsigned q, uint8_t old_th, uint8_t new_th){
  int i;
  if(q < 1 || q > 2) return;
  if((old_th & 0x40) == (new_th & 0x40)) return;
  i = (int)q - 1;
  if(cpu.cycles >= pump_pad_timeout[i]) pump_pad_cnt[i] = 0;
  if(new_th & 0x40) pump_pad_cnt[i]++;
  pump_pad_timeout[i] = cpu.cycles + PUMP_PAD_TIMEOUT;
  pump_io_log("wr", q, new_th, new_th, pump_pad_cnt[i]);
}
static inline uint8_t pump_pad_rd(unsigned q){
  int i = (int)q - 1;
  uint8_t th = io_th[q] & 0x40;
  uint8_t ph;
  if(cpu.cycles >= pump_pad_timeout[i]) pump_pad_cnt[i] = 0;
  if(th){ ph = (pump_pad_cnt[i] == 3) ? 0 : pump_pad_th1[i]; }
  else{
    if(pump_pad_cnt[i] == 2) ph = (uint8_t)(pump_pad_th0[i] | 0x0F);
    else if(pump_pad_cnt[i] == 3) ph = (uint8_t)(pump_pad_th0[i] & 0x30);
    else ph = (uint8_t)(pump_pad_th0[i] | 0x0C);
  }
  { uint8_t inv = (uint8_t)(~ph); uint8_t rv = (uint8_t)(0x80 | th | (inv & 0x3F)); pump_io_log("rd", q, rv, th, pump_pad_cnt[(int)q-1]); return rv; }
}
static long pump_cnt_ym = 0;
static FILE *pump_t217 = 0;
static long pump_cnt_status, pump_cnt_data_rd, pump_cnt_data_wr, pump_cnt_hvc;
static long pump_cnt_io_rd, pump_cnt_io_wr, pump_cnt_z80, pump_cnt_tmss, pump_cnt_rsv;
static long pump_cnt_dma_trig = 0;
static long pump_cnt_refresh_mclk = 0;
static long pump_cnt_fifo_stall_mclk = 0;
// Refresh-corrected MCLK (fork genesis.c: REFRESH_DELAY 2 per REFRESH_INTERVAL 128:
// +14 MCLK per 896 MCLK of 68k time, applied at sync points; global floor formula matches
// the running-counter total exactly). Without this the phase clock runs 1.5625% slow and
// phase-derived VDP waits (~44% of seed path) run ~386k base cycles long.
static long pump_extra_mclk = 0;
static long pump_rc = 0;
static long pump_last_mclk = 0;
static long pump_fifo_retire[4];
static int pump_fifo_n = 0;
static inline long pump_mclk(void){ return cpu.cycles*7L + pump_extra_mclk; }
#include "z80core.h"
static inline void pump_refresh(void){ long cur = cpu.cycles*7L + pump_extra_mclk; pump_rc += cur - pump_last_mclk; pump_last_mclk = cur; long n = pump_rc / 896L; if(n){ pump_extra_mclk += 14L*n; pump_cnt_refresh_mclk += 14L*n; pump_rc %= 896L; } }
static inline void pump_refresh_free(void){ long cur = cpu.cycles*7L + pump_extra_mclk; long before = cur - 28L; if(before < pump_last_mclk) return; pump_rc += before - pump_last_mclk; long n = pump_rc/896L; long delay = 14L*n; if(delay){ pump_rc %= 896L; pump_rc += delay; long n2 = pump_rc/896L; if(n2){ delay += 14L*n2; pump_rc %= 896L; } pump_extra_mclk += delay; pump_cnt_refresh_mclk += delay; cur += delay; } pump_last_mclk = cur; pump_rc += 28L; pump_rc %= 896L; }
static inline void pump_refresh_nowait(void){ long cur = cpu.cycles*7L + pump_extra_mclk; pump_rc += cur - pump_last_mclk; pump_last_mclk = cur; pump_rc %= 896L; }
#define PUMP_VDP_PHASE 762L /* v35t: phase 762 (retuned for v35s costs; fork-true K~640; absorbs ~120 residual; revisit with costs) */
static const long PUMP_H40_HSYNC[17] = {19L,20L,20L,20L,18L,20L,20L,20L,18L,20L,20L,20L,18L,20L,20L,20L,19L};
static inline long pump_vdp_mclk(void){ return pump_mclk() + PUMP_VDP_PHASE; }
static inline void pump_vdp_decode(long vm, long *vc_out, long *hslot_out){
  long pos = vm % PUMP_MCLK_FRAME;
  long idx = pos / PUMP_MCLK_LINE;
  long off = pos % PUMP_MCLK_LINE;
  long vc = (idx < 235L) ? idx : (485L + (idx - 235L));
  long hs;
  if(vdp_reg[12] & 0x01){
    if(off < 288L){ hs = 165L + off/16L; }
    else if(off < 304L){ hs = 229L; }
    else if(off < 636L){ long o = off-304L; long k = 0L; while(k < 17L && o >= PUMP_H40_HSYNC[k]){ o -= PUMP_H40_HSYNC[k]; k++; } hs = 230L + k; }
    else if(off < 780L){ hs = 247L + (off-636L)/16L; }
    else { hs = (off-780L)/16L; }
  } else {
    if(off < 300L){ hs = 133L + off/20L; }
    else if(off < 760L){ hs = 233L + (off-300L)/20L; }
    else { hs = (off-760L)/20L; }
  }
  *vc_out = vc; *hslot_out = hs;
}
static inline void pump_fifo_pop_expired(long cur){ while(pump_fifo_n>0 && pump_fifo_retire[0]<=cur){ for(int i=1;i<pump_fifo_n;i++) pump_fifo_retire[i-1]=pump_fifo_retire[i]; pump_fifo_n--; } }
static inline void pump_fifo_data_write(void){ long cur = cpu.cycles*7L + pump_extra_mclk; pump_fifo_pop_expired(cur); if(pump_fifo_n>=4){ long wait = pump_fifo_retire[0]-cur; if(wait>0){ long add68=(wait+6L)/7L; cpu.cycles+=add68; pump_cnt_fifo_stall_mclk += add68*7L; cur = cpu.cycles*7L + pump_extra_mclk; } pump_fifo_pop_expired(cur); while(pump_fifo_n>=4){ long w2=pump_fifo_retire[0]-cur; long a2=w2>0?(w2+6L)/7L:1L; cpu.cycles+=a2; pump_cnt_fifo_stall_mclk += a2*7L; cur=cpu.cycles*7L+pump_extra_mclk; pump_fifo_pop_expired(cur); } } long slot=((vdp_reg[12]&0x01)?16L:20L); pump_fifo_retire[pump_fifo_n++]=cur+slot*2L; }
static inline long pump_frame_idx(void){ return pump_mclk() / PUMP_MCLK_FRAME; }
static inline long pump_line(void){ return (pump_mclk() % PUMP_MCLK_FRAME) / PUMP_MCLK_LINE; }
static inline int pump_in_vblank(void){ return pump_line() >= 224L; }
static void (*pump_frame_fn)(long) = 0;
static long pump_frame_applied = 0;
static inline void pump_latch_update(void){
  long m = pump_mclk();
  long f = m / PUMP_MCLK_FRAME;
  if(f > vint_acked_frame && (m % PUMP_MCLK_FRAME) >= PUMP_MCLK_VINT) vint_pending = 1;
}
static inline void pump_run_vblank(void){ z80_catchup();
  if(pump_depth || !pump_vblank_fn) return;
  pump_depth = 1;
  vint_pending = 0;
  { long _m = pump_mclk(); long _f = _m / PUMP_MCLK_FRAME; long _pos = _m % PUMP_MCLK_FRAME; vint_acked_frame = (_pos >= PUMP_MCLK_VINT) ? _f : _f - 1; }
  if(pump_frame_fn && pump_frame != pump_frame_applied){ pump_frame_applied = pump_frame; pump_frame_fn(pump_frame); }
  pump_vblank_fn();
  /* v40 replay clock: exit-apply for the NEXT main loop. Proven by start-60 (1-frame
     edge window at boot): entry-apply alone leaves the following main loop one frame
     late vs the oracle (kit applies frame-N before frame N is emulated; entry-apply
     runs after frame N's main loop). Handler keeps entry state (matches oracle: kit
     frame-N+1 lands at end of the handler's own vdp-frame, i.e. after it runs).
     Idempotent: the next entry finds pump_frame==applied and skips. */
  if(pump_frame_fn){ pump_frame_applied = pump_frame + 1; pump_frame_fn(pump_frame + 1); }
  pump_depth = 0;
  if(pump_frame_limit > 0 && ++pump_frame >= pump_frame_limit && pump_jb_set) longjmp(pump_jb, 1);
}
static unsigned pump_tick_n = 0;
static inline void pump_tick_slow(void){
  pump_refresh();
  pump_latch_update();
  if(!pump_depth && vint_pending && ((cpu.SR >> 8) & 7) < 6) pump_run_vblank();
}
static inline void pump_loop_tick(void){
  if(!pump_enabled) return;
  if((++pump_tick_n & 63u) == 0) pump_tick_slow();
}
static inline void pump_advance(void){
  if(!pump_enabled) return;
  pump_refresh();  /* v35p_smooth_20261206: accrue every memop (fork timeslices are fine); kills 20k+ stale-rc lumps (B6 #3 +350) */
  if((++pump_ops & 1023u) != 0){
    if(vint_pending && !pump_depth && ((cpu.SR >> 8) & 7) < 6) pump_run_vblank();
    return;
  }
  pump_refresh();
  pump_latch_update();
  if(pump_depth) return;
  if(vint_pending && ((cpu.SR >> 8) & 7) < 6) pump_run_vblank();
}
static inline uint16_t pump_status_rd(void){
  pump_refresh_free(); pump_refresh();
  long m = pump_mclk();
  long vm = pump_vdp_mclk();
  long vc, hs; pump_vdp_decode(vm, &vc, &hs);
  long pos = vm % PUMP_MCLK_FRAME;
  uint16_t v = 0x0200;
  vdp_pending = 0;
  if(pos >= PUMP_MCLK_VINT || !(vdp_reg[1] & 0x40)) v |= 0x0008;
  if(vint_pending) v |= 0x0080;
  if(m < dma_busy_until_mclk) v |= 0x0002;
  if((vdp_reg[12] & 0x01) ? (hs > 178) : (hs > 233)) v |= 0x0004;
  pump_cnt_status++;
  cpu.cycles += PUMP_VDP_COST;
  pump_refresh_nowait();
  return v;
}
static inline uint16_t pump_hvc_rd(void){
  pump_refresh_free(); pump_refresh();
  long vm = pump_vdp_mclk();
  long vc, hs; pump_vdp_decode(vm, &vc, &hs);
  long hc = hs;
  pump_cnt_hvc++;
  cpu.cycles += PUMP_VDP_COST;
  pump_refresh_nowait();
  return (uint16_t)(((vc & 0xFF) << 8) | (hc & 0xFF));
}
static inline void pump_ctrl_wr(uint16_t w){
  pump_refresh_free(); pump_refresh();
  cpu.cycles += PUMP_VDP_COST;
  if(vdp_pending){
    vdp_pending = 0;
    vdp_addr = (vdp_addr & 0x3FFF) | (((uint32_t)w << 14) & 0x1C000);
    if (vdp_reg[1] & 0x10) vdp_cd = (vdp_cd & 0x03) | ((w >> 2) & 0xFC); else vdp_cd = (vdp_cd & 0x23) | (((w >> 2) & ~0x23) & 0xFF);
    {
      long len = (vdp_reg[19] | ((long)vdp_reg[20] << 8));
      dma_len_recent = 0;
      if((vdp_cd & 0x20) && len > 0 && len < 0x10000 && ((vdp_reg[23] & 0x80) == 0)){
        long wait = 64L + PUMP_DMA_MCLK_PER_WORD * len;
        cpu.cycles += (wait + 6L) / 7L;
        pump_refresh(); pump_last_mclk = cpu.cycles*7L + pump_extra_mclk;
        dma_busy_until_mclk = pump_last_mclk;
        pump_cnt_dma_trig++;
      } else {
        if((vdp_cd & 0x20) && len > 0 && len < 0x10000)
          dma_busy_until_mclk = pump_mclk() + 64L + PUMP_DMA_MCLK_PER_WORD * len;
        pump_refresh_nowait();
      }
    }
    return;
  }
  vdp_addr = (vdp_addr & 0x1C000) | (w & 0x3FFF);
  vdp_cd = (vdp_cd & 0x3C) | (w >> 14);
  if((w & 0xC000) == 0x8000){
    uint8_t r = (w >> 8) & 0x1F; vdp_reg[r] = w & 0xFF;
    if(r == 1){
      int en = (w & 0x20) != 0;
      if(en && !vint_enabled){
        long m = pump_mclk(); long f = m / PUMP_MCLK_FRAME;
        if((m % PUMP_MCLK_FRAME) >= PUMP_MCLK_VINT) vint_acked_frame = f;
        pump_latch_update();
      }
      vint_enabled = en;
    }
    if(r == 19 || r == 20) dma_len_recent = 1;
  } else {
    vdp_pending = 1;
  }
  pump_refresh_nowait();
}
// ---- end headless bus pump v34 ----
// ---- bus-range handlers (v34: data-port accesses cost VDP cycles too) ----
// VINT pending latches at vint_line even when VINT disabled (fork FLAG2_VINT_PENDING); delivery gated on enable+IPL.
// Status bit3 = line>=224 OR display off (fork is_active = state!=INACTIVE && DISP_EN); status read clears address-pending.
// VDP port decode (matches fork genesis.c vdp_port_read/write): 00-03 data, 04-07 control, 08-0F HVC.
// Long writes to C00004 split halves to 04/06: BOTH hit control (second half is address completion, may trigger DMA).
static inline uint16_t pump_rd16(uint32_t x){
  if(x >= 0xC00000 && x < 0xC00020){
    if(x < 0xC00004) { pump_refresh_free(); pump_refresh(); pump_cnt_data_rd++; cpu.cycles += PUMP_VDP_COST; pump_refresh_nowait(); return 0; }
    if(x < 0xC00008) return pump_status_rd();
    if(x < 0xC00010) return pump_hvc_rd();
    return 0;
  }
  if(x >= 0xA10000 && x < 0xA10100){
    unsigned p = (x >> 1) & 0xFF;
    pump_cnt_io_rd++;
    pump_refresh_free();
    uint16_t rv;
    if(p == 0) rv = 0x80;
    else if(p < 3) rv = (uint16_t)pump_pad_rd(p);
    else if(p < 4) rv = (uint16_t)(0xBF | (io_th[p] & 0x40));
    else if(p < 8) rv = io_ctrl[p - 4];
    else rv = 0xFF;
    pump_refresh_nowait();
    return rv;
  }
  if(x >= 0xA00000 && x < 0xA02000) { pump_refresh_free(); pump_cnt_z80++; cpu.cycles += 1; z80_catchup(); uint16_t rv = (pump_z80[x & 0x1FFF] << 8) | pump_z80[(x + 1) & 0x1FFF]; pump_refresh_nowait(); return rv; }
  if(x >= 0xA11000 && x < 0xA12000) { pump_cnt_tmss++; return 0; }
  pump_cnt_rsv++;
  return (MEM[x] << 8) | MEM[(x + 1) & 0xFFFFFF];
}
static inline uint8_t pump_rd8(uint32_t x){
  if(x >= 0xC00000 && x < 0xC00020){
    if(x < 0xC00004) { pump_refresh_free(); pump_refresh(); pump_cnt_data_rd++; cpu.cycles += PUMP_VDP_COST; pump_refresh_nowait(); return 0; }
    if(x < 0xC00008) { uint16_t s = pump_status_rd(); return (x & 1) ? (uint8_t)s : (uint8_t)(s >> 8); }
    if(x < 0xC00010) { uint16_t h = pump_hvc_rd(); return (x & 1) ? (uint8_t)h : (uint8_t)(h >> 8); }
    return 0;
  }
  if(x >= 0xA10000 && x < 0xA10100){
    unsigned p = (x >> 1) & 0xFF;
    pump_cnt_io_rd++;
    pump_refresh_free();
    uint8_t rv;
    if(p == 0) rv = 0x80;
    else if(p < 3) rv = (uint8_t)pump_pad_rd(p);
    else if(p < 4) rv = (uint8_t)(0xBF | (io_th[p] & 0x40));
    else if(p < 8) rv = io_ctrl[p - 4];
    else rv = 0xFF;
    pump_refresh_nowait();
    return rv;
  }
  if(x >= 0xA00000 && x < 0xA02000) { pump_refresh_free(); pump_cnt_z80++; cpu.cycles += 1; z80_catchup(); uint8_t rv = pump_z80[x & 0x1FFF]; pump_refresh_nowait(); return rv; }
  if(x >= 0xA11000 && x < 0xA12000) { pump_cnt_tmss++; return 0; }
  pump_cnt_rsv++;
  return MEM[x];
}
static inline void pump_wr16(uint32_t x, uint16_t v){
  if(x >= 0xC00000 && x < 0xC00020){
    if(x < 0xC00004){ pump_refresh_free(); pump_refresh(); pump_cnt_data_wr++; cpu.cycles += PUMP_VDP_COST; pump_fifo_data_write(); pump_refresh_nowait(); return; }
    if(x < 0xC00008){ pump_ctrl_wr(v); return; }
    return;
  }
  if(x >= 0xA10000 && x < 0xA10100){
    unsigned p = (x >> 1) & 0xFF;
    pump_cnt_io_wr++;
    pump_refresh_free();
    if(p >= 1 && p < 4){ uint8_t o_th = io_th[p]; io_th[p] = (uint8_t)(v & 0x40); pump_pad_data_wr(p, o_th, io_th[p]); }
    else if(p >= 4 && p < 8) io_ctrl[p - 4] = v & 0xFF;
    pump_refresh_nowait();
    return;
  }
  if(x >= 0xA00000 && x < 0xA02000){ pump_refresh_free(); pump_cnt_z80++; cpu.cycles += 1; z80_catchup(); pump_z80[x & 0x1FFF] = v >> 8; pump_z80[(x + 1) & 0x1FFF] = v & 0xFF; pump_refresh_nowait(); return; }
  if(x >= 0xA11000 && x < 0xA12000){ pump_cnt_tmss++; if(x==0xA11100){ Z80.bus_held=((v&0x0100)!=0); z80_resync(); } if(x==0xA11200){ if(v&0x0100){ Z80.reset_held=0; Z80.started=1; } else { Z80.reset_held=1; z80_reset_regs(); } z80_resync(); } return; }
  pump_cnt_rsv++;
  MEM[x] = v >> 8; MEM[(x + 1) & 0xFFFFFF] = v & 0xFF;
}
static inline void pump_wr8(uint32_t x, uint8_t v){
  if(x >= 0xC00000 && x < 0xC00020){
    if(x < 0xC00004){ pump_refresh_free(); pump_refresh(); pump_cnt_data_wr++; cpu.cycles += PUMP_VDP_COST; pump_fifo_data_write(); pump_refresh_nowait(); return; }
    if(x < 0xC00008){ uint16_t w = ((uint16_t)v << 8) | v; pump_ctrl_wr(w); return; }
    return;
  }
  if(x >= 0xA10000 && x < 0xA10100){
    unsigned p = (x >> 1) & 0xFF;
    pump_cnt_io_wr++;
    pump_refresh_free();
    if(p >= 1 && p < 4){ uint8_t o_th = io_th[p]; io_th[p] = (uint8_t)(v & 0x40); pump_pad_data_wr(p, o_th, io_th[p]); }
    else if(p >= 4 && p < 8) io_ctrl[p - 4] = v;
    pump_refresh_nowait();
    return;
  }
  if(x >= 0xA00000 && x < 0xA02000){ pump_refresh_free(); pump_cnt_z80++; cpu.cycles += 1; z80_catchup(); pump_z80[x & 0x1FFF] = v; pump_refresh_nowait(); return; }
  if(x >= 0xA11000 && x < 0xA12000){ pump_cnt_tmss++; if(x==0xA11100){ Z80.bus_held=((v&0x01)!=0); z80_resync(); } if(x==0xA11200){ if(v&0x01){ Z80.reset_held=0; Z80.started=1; } else { Z80.reset_held=1; z80_reset_regs(); } z80_resync(); } return; }
  pump_cnt_rsv++;
  MEM[x] = v;
}

#ifdef PUMP_TRACE_WRITES
#include <sys/auxv.h>
static FILE *pump_trace_fp = 0;
static inline void pump_trace_wr(uint32_t x, uint8_t v){
  if(x < 0xFFC000 || x >= 0xFFD000) return;
  if(!pump_trace_fp){ pump_trace_fp = fopen("pump_writes.log", "w"); fprintf(pump_trace_fp, "BASE %lx\n", (unsigned long)getauxval(AT_PHDR)); }
  if(!pump_trace_fp) return;
  fprintf(pump_trace_fp, "W %06X %02X %p %p %p\n", x, v, __builtin_return_address(0), __builtin_return_address(1), __builtin_return_address(2));
}
#endif
static inline uint8_t RD8(uint32_t a){ uint32_t x=a&0xFFFFFF; pump_advance(); if(pump_enabled&&x>=0xA00000&&x<0xFF0000) return pump_rd8(x); return MEM[x]; }
static inline uint16_t RD16(uint32_t a){ uint32_t x=a&0xFFFFFF; pump_advance(); if(pump_enabled&&x>=0xA00000&&x<0xFF0000) return pump_rd16(x); return (MEM[x]<<8)|MEM[(x+1)&0xFFFFFF]; }
static inline uint32_t RD32(uint32_t a){ return (RD16(a)<<16)|RD16(a+2); }
static inline void WR8(uint32_t a,uint8_t v){ uint32_t x=a&0xFFFFFF; pump_advance(); if(pump_enabled&&x>=0xA00000&&x<0xFF0000){ pump_wr8(x,v); return; } if(x>=0x200000){ MEM[x]=v;
#ifdef PUMP_TRACE_WRITES
 pump_trace_wr(x,v);
#endif
 } }
static inline void WR16(uint32_t a,uint16_t v){ uint32_t x=a&0xFFFFFF; pump_advance(); if(pump_enabled&&x>=0xA00000&&x<0xFF0000){ pump_wr16(x,v); return; } WR8(a,v>>8); WR8(a+1,v&0xFF); }
static inline void WR32(uint32_t a,uint32_t v){ WR16(a,v>>16); WR16(a+2,v&0xFFFF); }
// MOVE semantics (HW): V=0 C=0, X preserved, N/Z by result. Matches interp set_f(86,0)+set_f(67,0)+set_nz.
static inline void move_flags16(uint16_t r){ cpu.SR &= ~0x0003; if(r==0) cpu.SR|=0x0004; else cpu.SR&=~0x0004; if(r&0x8000) cpu.SR|=0x0008; else cpu.SR&=~0x0008; }
static inline void move_flags8(uint8_t r){ cpu.SR &= ~0x000F; if(r==0) cpu.SR|=0x0004; else cpu.SR&=~0x0004; if(r&0x80) cpu.SR|=0x0008; else cpu.SR&=~0x0008; }
static inline void move_flags32(uint32_t r){ cpu.SR &= ~0x0003; if(r==0) cpu.SR|=0x0004; else cpu.SR&=~0x0004; if(r&0x80000000) cpu.SR|=0x0008; else cpu.SR&=~0x0008; }
// CMP (X preserved, N/Z/V/C by dst-src)
static inline void cmp_flags8(uint8_t d, uint8_t s){ uint8_t r=d-s; cpu.SR&=~0x000F; if((int8_t)r<0)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; if(((d^s)&(d^r)&0x80)!=0)cpu.SR|=0x0002; if(d<s)cpu.SR|=0x0001; }
static inline void cmp_flags16(uint16_t d, uint16_t s){ uint16_t r=d-s; cpu.SR&=~0x000F; if((int16_t)r<0)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; if(((d^s)&(d^r)&0x8000)!=0)cpu.SR|=0x0002; if(d<s)cpu.SR|=0x0001; }
static inline void add_flags16(uint16_t d, uint16_t s, uint16_t *out){ uint32_t w=(uint32_t)d+(uint32_t)s; uint16_t r=(uint16_t)w; cpu.SR&=~0x001F; if(w&0x10000)cpu.SR|=0x0011; if(((~(d^s))&(d^r)&0x8000)!=0)cpu.SR|=0x0002; if((int16_t)r<0)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; *out=r; }
static inline void sub_flags16(uint16_t d, uint16_t s, uint16_t *out){ uint16_t r=d-s; cpu.SR&=~0x001F; if(d<s)cpu.SR|=0x0011; if((((d^s))&(d^r)&0x8000)!=0)cpu.SR|=0x0002; if((int16_t)r<0)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; *out=r; }
static inline void sub_flags32(uint32_t d, uint32_t s, uint32_t *out){ uint32_t r=d-s; cpu.SR&=~0x001F; if(d<s)cpu.SR|=0x0011; if((((d^s))&(d^r)&0x80000000)!=0)cpu.SR|=0x0002; if((int32_t)r<0)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; *out=r; }
static inline void cmpa_flags32(uint32_t d, int32_t s){ uint32_t u=(uint32_t)s, r=d-u; cpu.SR&=~0x000F; if((int32_t)r<0)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; if((((d^u))&(d^r)&0x80000000)!=0)cpu.SR|=0x0002; if(d<u)cpu.SR|=0x0001; }
static inline void tst_flags32(uint32_t v){ cpu.SR&=~0x000F; if((int32_t)v<0)cpu.SR|=0x0008; if(v==0)cpu.SR|=0x0004; }
static inline void tst_flags16(uint16_t v){ cpu.SR&=~0x000F; if((int16_t)v<0)cpu.SR|=0x0008; if(v==0)cpu.SR|=0x0004; }
static inline void tst_flags8(uint8_t v){ cpu.SR&=~0x000F; if((int8_t)v<0)cpu.SR|=0x0008; if(v==0)cpu.SR|=0x0004; }
// AND/OR logic (HW): X preserved, V=C=0, N/Z by result.
static inline void logic_flags8(uint8_t r){ uint16_t x=cpu.SR&0x0010; cpu.SR&=~0x000F; cpu.SR|=x; if(r==0)cpu.SR|=0x0004; if(r&0x80)cpu.SR|=0x0008; }
static inline void add_flags8(uint8_t d, uint8_t s, uint8_t *out){ uint16_t w=(uint16_t)d+(uint16_t)s; uint8_t r=(uint8_t)w; cpu.SR&=~0x001F; if(w&0x100)cpu.SR|=0x0011; if(((~(d^s))&(d^r)&0x80)!=0)cpu.SR|=0x0002; if((int8_t)r<0)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; *out=r; }
static inline void cmp_flags32(uint32_t d, uint32_t s){ uint32_t r=d-s; cpu.SR&=~0x000F; if((int32_t)r<0)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; if(((d^s)&(d^r)&0x80000000)!=0)cpu.SR|=0x0002; if(d<s)cpu.SR|=0x0001; }
// AND/OR word logic (HW): X preserved, V=C=0, N/Z by result.
static inline void and_flags16(uint16_t r){ uint16_t x=cpu.SR&0x0010; cpu.SR&=~0x000F; cpu.SR|=x; if(r==0)cpu.SR|=0x0004; if(r&0x8000)cpu.SR|=0x0008; }
static inline void or_flags16(uint16_t r){ uint16_t x=cpu.SR&0x0010; cpu.SR&=~0x000F; cpu.SR|=x; if(r==0)cpu.SR|=0x0004; if(r&0x8000)cpu.SR|=0x0008; }
// EOR word logic (HW): X=N=result MSB, V=C=0.
static inline void eor_flags16(uint16_t r){ cpu.SR&=~0x000F; if(r&0x8000)cpu.SR|=0x0018; if(r==0)cpu.SR|=0x0004; }
static inline void sub_flags8(uint8_t d, uint8_t s, uint8_t *out){ uint8_t r=d-s; cpu.SR&=~0x001F; if(d<s)cpu.SR|=0x0011; if((((d^s))&(d^r)&0x80)!=0)cpu.SR|=0x0002; if((int8_t)r<0)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; *out=r; }
static inline void eor_flags8(uint8_t r){ cpu.SR&=~0x000F; if(r&0x80)cpu.SR|=0x0018; if(r==0)cpu.SR|=0x0004; }
static inline void add_flags32(uint32_t d, uint32_t s, uint32_t *out){ uint64_t w=(uint64_t)d+(uint64_t)s; uint32_t r=(uint32_t)w; cpu.SR&=~0x001F; if(w&0x100000000ULL)cpu.SR|=0x0011; if(((~(d^s))&(d^r)&0x80000000)!=0)cpu.SR|=0x0002; if((int32_t)r<0)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; *out=r; }
static inline void or_flags32(uint32_t r){ uint16_t x=cpu.SR&0x0010; cpu.SR&=~0x000F; cpu.SR|=x; if(r==0)cpu.SR|=0x0004; if(r&0x80000000)cpu.SR|=0x0008; }
static inline void and_flags32(uint32_t r){ uint16_t x=cpu.SR&0x0010; cpu.SR&=~0x000F; cpu.SR|=x; if(r==0)cpu.SR|=0x0004; if(r&0x80000000)cpu.SR|=0x0008; }
static inline void eor_flags32(uint32_t r){ cpu.SR&=~0x000F; if(r&0x80000000)cpu.SR|=0x0018; if(r==0)cpu.SR|=0x0004; }
// DIVU.W (HW: X preserved, C=0; zero-divide traps, overflow leaves Dn unchanged).
static inline void divu_w(uint32_t *pd, uint16_t s){ uint16_t _x=cpu.SR&0x0010; if(s==0){ cpu.SR&=~0x0001; cpu.SR|=0x0002; return; } uint32_t d=*pd; uint32_t q=d/s, r=d%s; if(q>0xFFFF){ cpu.SR&=~0x0001; cpu.SR|=0x0002; return; } uint16_t _q=(uint16_t)q; *pd=(r<<16)|_q; cpu.SR&=~0x000F; cpu.SR|=_x; if(_q&0x8000)cpu.SR|=0x0008; if(_q==0)cpu.SR|=0x0004; }
// DIVS.W (HW: X preserved, C=0; quotient must fit int16, else V + Dn unchanged).
static inline void divs_w(uint32_t *pd, int16_t s){ uint16_t _x=cpu.SR&0x0010; if(s==0){ cpu.SR&=~0x0001; cpu.SR|=0x0002; return; } int64_t d=(int32_t)*pd, t=(int64_t)s; int64_t q=d/t, r=d%t; if(q<-32768||q>32767){ cpu.SR&=~0x0001; cpu.SR|=0x0002; return; } uint16_t _q=(uint16_t)(q&0xFFFF); *pd=(((uint32_t)(r&0xFFFF))<<16)|_q; cpu.SR&=~0x000F; cpu.SR|=_x; if(_q&0x8000)cpu.SR|=0x0008; if(_q==0)cpu.SR|=0x0004; }
// Dynamic shifts (oracle m68k.cpu: count mod 64; X updated iff count!=0; count 0 -> C=0, X kept).
static inline void lsl_dyn(uint32_t *pd, uint32_t c, int sz){ uint32_t W=sz==2?32:(sz==1?16:8); uint32_t M=W==32?0xFFFFFFFFU:((1U<<W)-1); uint32_t v=*pd&M; uint32_t n=c&63; uint16_t x=cpu.SR&0x0010; uint32_t r,C,X; if(n>=W){ if(n==W){ r=0; C=v&1; X=C?0x0010:0; } else { r=0; C=0; X=0; } } else if(n==0){ r=v; C=0; X=x; } else { r=(v<<n)&M; C=(v>>(W-n))&1; X=C?0x0010:0; } *pd=(*pd&~M)|r; cpu.SR&=~0x001F; cpu.SR|=X|(C?1:0); if((r>>(W-1))&1)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; }
static inline void lsr_dyn(uint32_t *pd, uint32_t c, int sz){ uint32_t W=sz==2?32:(sz==1?16:8); uint32_t M=W==32?0xFFFFFFFFU:((1U<<W)-1); uint32_t v=*pd&M; uint32_t n=c&63; uint16_t x=cpu.SR&0x0010; uint32_t r,C,X; if(n>=W){ if(n==W){ r=0; C=(v>>(W-1))&1; X=C?0x0010:0; } else { r=0; C=0; X=0; } } else if(n==0){ r=v; C=0; X=x; } else { r=v>>n; C=(v>>(n-1))&1; X=C?0x0010:0; } *pd=(*pd&~M)|r; cpu.SR&=~0x001F; cpu.SR|=X|(C?1:0); if((r>>(W-1))&1)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; }
static inline void asl_dyn(uint32_t *pd, uint32_t c, int sz){ uint32_t W=sz==2?32:(sz==1?16:8); uint32_t M=W==32?0xFFFFFFFFU:((1U<<W)-1); uint32_t v=*pd&M; uint32_t n=c&63; uint16_t x=cpu.SR&0x0010; uint32_t r=v,C=0,X=x,Vv=0; if(n!=0){ r=v; for(uint32_t i=0;i<n;i++){ uint32_t old=r; r=(r<<1)&M; if(((old^r)>>(W-1))&1)Vv=1; } C=(n<=W)?((v>>(W-n))&1):0; X=C?0x0010:0; } *pd=(*pd&~M)|r; cpu.SR&=~0x001F; cpu.SR|=X|(C?1:0); if((r>>(W-1))&1)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; if(Vv)cpu.SR|=0x0002; }
static inline void asr_dyn(uint32_t *pd, uint32_t c, int sz){ uint32_t W=sz==2?32:(sz==1?16:8); uint32_t M=W==32?0xFFFFFFFFU:((1U<<W)-1); uint32_t v=*pd&M; uint32_t n=c&63; uint16_t x=cpu.SR&0x0010; uint32_t r,C,X; uint32_t sg=(v>>(W-1))&1; if(n>=W){ r=sg?M:0; C=sg; X=sg?0x0010:0; } else if(n==0){ r=v; C=0; X=x; } else { r=(v>>n)|(sg? (0xFFFFFFFFU<<(W-n))&M : 0); C=(v>>(n-1))&1; X=C?0x0010:0; } *pd=(*pd&~M)|r; cpu.SR&=~0x001F; cpu.SR|=X|(C?1:0); if((r>>(W-1))&1)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; }
static inline void ror_dyn(uint32_t *pd, uint32_t c, int sz){ uint32_t W=sz==2?32:(sz==1?16:8); uint32_t M=W==32?0xFFFFFFFFU:((1U<<W)-1); uint32_t v=*pd&M; uint32_t m=c&(W-1); uint32_t r=m?(((v>>m)|(v<<(W-m)))&M):v; uint32_t C=((c&63)==0)?0:((r>>(W-1))&1); *pd=(*pd&~M)|r; cpu.SR&=~0x000F; if(C)cpu.SR|=0x0001; if((r>>(W-1))&1)cpu.SR|=0x0008; if(r==0)cpu.SR|=0x0004; }
// ADDX/SUBX (X in+out; Z sticky: cleared iff result nonzero).
static inline void addx_dyn(uint32_t *pd, uint32_t s, int sz){ uint32_t W=sz==2?32:(sz==1?16:8); uint32_t M=W==32?0xFFFFFFFFU:((1U<<W)-1); uint32_t S=1U<<(W-1); uint32_t d=*pd&M; s&=M; uint64_t w=(uint64_t)d+(uint64_t)s+((cpu.SR>>4)&1); uint32_t r=(uint32_t)w&M; cpu.SR&=~0x001B; if((w>>W)&1)cpu.SR|=0x0011; if(r&S)cpu.SR|=0x0008; if(((~(d^s))&(d^r))&S)cpu.SR|=0x0002; if(r)cpu.SR&=~0x0004; *pd=(*pd&~M)|r; }
static inline void subx_dyn(uint32_t *pd, uint32_t s, int sz){ uint32_t W=sz==2?32:(sz==1?16:8); uint32_t M=W==32?0xFFFFFFFFU:((1U<<W)-1); uint32_t S=1U<<(W-1); uint32_t d=*pd&M; s&=M; uint64_t w=(uint64_t)d-(uint64_t)s-((cpu.SR>>4)&1); uint32_t r=(uint32_t)w&M; cpu.SR&=~0x001B; if((w>>W)!=0)cpu.SR|=0x0011; if(r&S)cpu.SR|=0x0008; if((((d^s))&(d^r))&S)cpu.SR|=0x0002; if(r)cpu.SR&=~0x0004; *pd=(*pd&~M)|r; }
// SBCD Dx,Dy (BCD Dy-Dx-X; oracle m68k.cpu sbcd_dx_dy).
static inline void sbcd_8(uint32_t *pd, uint32_t s){ uint32_t d=*pd&0xFF; s&=0xFF; uint32_t x=(cpu.SR>>4)&1; uint8_t lo=(d&0xF)-(s&0xF)-x; uint32_t corf=(lo>0xF)?6:0; uint16_t t=d-s-x; uint32_t Cc=(t>>8)&1; uint32_t res=t&0xFF; uint32_t k=Cc?(corf|0x60):corf; uint16_t t2=res-k; uint32_t res2=t2&0xFF; uint32_t XC=Cc?1:((t2>>8)&1); cpu.SR&=~0x001B; if(XC)cpu.SR|=0x0011; if((res2>>7)&1)cpu.SR|=0x0008; if((((res^k)&(res^res2))>>7)&1)cpu.SR|=0x0002; if(res2)cpu.SR&=~0x0004; *pd=(*pd&~0xFF)|res2; }
// LIFT-TRAP: the original ROM executes an illegal/unreachable instruction here.
static inline void lift_trap(void){ fprintf(stderr, "LIFT-TRAP\n"); abort(); }
#endif
