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
#include <setjmp.h>
static int pump_enabled = 0;
static void (*pump_vblank_fn)(void) = 0;
static long pump_frame = 0;
static long pump_frame_limit = 0;
static int pump_depth = 0;
static unsigned long pump_ops = 0;
static long pump_last_vb_frame = -1;
static jmp_buf pump_jb;
static int pump_jb_set = 0;
static uint32_t cpu_usp = 0;
#define PUMP_LINE_CYCLES 488L
#define PUMP_FRAME_LINES 262L
#define PUMP_FRAME_CYCLES (PUMP_LINE_CYCLES*PUMP_FRAME_LINES)
static uint16_t vdp_reg[32];
static uint32_t vdp_addr;
static uint8_t vdp_cd;
static int vdp_pending;
static int vdp_vint;
static uint8_t pump_z80[0x2000];
static uint8_t io_ctrl[8];
static uint8_t io_th[8];
static long pump_cnt_status, pump_cnt_data_rd, pump_cnt_data_wr, pump_cnt_hvc;
static long pump_cnt_io_rd, pump_cnt_io_wr, pump_cnt_z80, pump_cnt_tmss, pump_cnt_rsv;
static inline long pump_frame_idx(void){ return cpu.cycles / PUMP_FRAME_CYCLES; }
static inline int pump_in_vblank(void){ return (cpu.cycles % PUMP_FRAME_CYCLES) >= PUMP_LINE_CYCLES*224L; }
static inline void pump_run_vblank(void){
  if(pump_depth || !pump_vblank_fn) return;
  pump_depth = 1;
  pump_vblank_fn();
  pump_depth = 0;
  if(pump_frame_limit > 0 && ++pump_frame >= pump_frame_limit && pump_jb_set) longjmp(pump_jb, 1);
}
static inline void pump_advance(void){
  if(!pump_enabled || pump_depth) return;
  if((++pump_ops & 1023u) != 0) return;
  long f = pump_frame_idx();
  if(f != pump_last_vb_frame && pump_in_vblank()){
    pump_last_vb_frame = f;
    vdp_vint = 1;
    pump_run_vblank();
  }
}
static inline uint16_t pump_status_rd(void){
  uint16_t v = 0x0200;
  if(pump_in_vblank()) v |= 0x0008;
  if(vdp_vint) v |= 0x0080;
  vdp_vint = 0;
  vdp_pending = 0;
  pump_cnt_status++;
  return v;
}
static inline uint16_t pump_hvc_rd(void){
  long fc = cpu.cycles % PUMP_FRAME_CYCLES;
  long vc = fc / PUMP_LINE_CYCLES;
  long hc = (fc % PUMP_LINE_CYCLES) * 255L / PUMP_LINE_CYCLES;
  pump_cnt_hvc++;
  return (uint16_t)(((vc & 0xFF) << 8) | (hc & 0xFF));
}
static inline void pump_ctrl_wr(uint16_t w){
  if(vdp_pending){
    vdp_pending = 0;
    vdp_addr = (vdp_addr & 0x3FFF) | (((uint32_t)w << 14) & 0x1C000);
    vdp_cd = (vdp_cd & 0x3C) | ((w >> 2) & 0x03);
    return;
  }
  vdp_addr = (vdp_addr & 0x1C000) | (w & 0x3FFF);
  vdp_cd = (vdp_cd & 0x3C) | (w >> 14);
  if((w & 0xC000) == 0x8000){
    vdp_reg[(w >> 8) & 0x1F] = w & 0xFF;
  } else {
    vdp_pending = 1;
  }
}
static inline uint16_t pump_rd16(uint32_t x){
  if(x >= 0xC00000 && x < 0xC00020){
    if(x == 0xC00000) { pump_cnt_data_rd++; return 0; }
    if(x == 0xC00004) return pump_status_rd();
    if(x == 0xC00008) return pump_hvc_rd();
    return 0;
  }
  if(x >= 0xA10000 && x < 0xA10100){
    unsigned p = (x >> 1) & 0xFF;
    pump_cnt_io_rd++;
    if(p == 0) return 0x80;
    if(p < 4) return (uint16_t)(0xBF | (io_th[p] & 0x40));
    if(p < 8) return io_ctrl[p - 4];
    return 0xFF;
  }
  if(x >= 0xA00000 && x < 0xA02000) { pump_cnt_z80++; return (pump_z80[x & 0x1FFF] << 8) | pump_z80[(x + 1) & 0x1FFF]; }
  if(x >= 0xA11000 && x < 0xA12000) { pump_cnt_tmss++; return 0; }
  pump_cnt_rsv++;
  return (MEM[x] << 8) | MEM[(x + 1) & 0xFFFFFF];
}
static inline uint8_t pump_rd8(uint32_t x){
  if(x >= 0xC00000 && x < 0xC00020){
    if(x == 0xC00004) return (uint8_t)(pump_status_rd() >> 8);
    if(x == 0xC00005) return (uint8_t)(pump_status_rd() & 0xFF);
    if(x == 0xC00000) { pump_cnt_data_rd++; return 0; }
    return 0;
  }
  if(x >= 0xA10000 && x < 0xA10100){
    unsigned p = (x >> 1) & 0xFF;
    pump_cnt_io_rd++;
    if(p == 0) return 0x80;
    if(p < 4) return (uint8_t)(0xBF | (io_th[p] & 0x40));
    if(p < 8) return io_ctrl[p - 4];
    return 0xFF;
  }
  if(x >= 0xA00000 && x < 0xA02000) { pump_cnt_z80++; return pump_z80[x & 0x1FFF]; }
  if(x >= 0xA11000 && x < 0xA12000) { pump_cnt_tmss++; return 0; }
  pump_cnt_rsv++;
  return MEM[x];
}
static inline void pump_wr16(uint32_t x, uint16_t v){
  if(x == 0xC00004){ pump_ctrl_wr(v); return; }
  if(x == 0xC00000){ pump_cnt_data_wr++; return; }
  if(x >= 0xC00000 && x < 0xC00020) return;
  if(x >= 0xA10000 && x < 0xA10100){
    unsigned p = (x >> 1) & 0xFF;
    pump_cnt_io_wr++;
    if(p >= 1 && p < 4) io_th[p] = v & 0x40;
    else if(p >= 4 && p < 8) io_ctrl[p - 4] = v & 0xFF;
    return;
  }
  if(x >= 0xA00000 && x < 0xA02000){ pump_cnt_z80++; pump_z80[x & 0x1FFF] = v >> 8; pump_z80[(x + 1) & 0x1FFF] = v & 0xFF; return; }
  if(x >= 0xA11000 && x < 0xA12000){ pump_cnt_tmss++; return; }
  pump_cnt_rsv++;
  MEM[x] = v >> 8; MEM[(x + 1) & 0xFFFFFF] = v & 0xFF;
}
static inline void pump_wr8(uint32_t x, uint8_t v){
  if(x >= 0xC00000 && x < 0xC00020){ pump_cnt_data_wr++; return; }
  if(x >= 0xA10000 && x < 0xA10100){
    unsigned p = (x >> 1) & 0xFF;
    pump_cnt_io_wr++;
    if(p >= 1 && p < 4) io_th[p] = v & 0x40;
    else if(p >= 4 && p < 8) io_ctrl[p - 4] = v;
    return;
  }
  if(x >= 0xA00000 && x < 0xA02000){ pump_cnt_z80++; pump_z80[x & 0x1FFF] = v; return; }
  if(x >= 0xA11000 && x < 0xA12000){ pump_cnt_tmss++; return; }
  pump_cnt_rsv++;
  MEM[x] = v;
}
// ---- end headless bus pump v26 ----
static inline uint8_t RD8(uint32_t a){ uint32_t x=a&0xFFFFFF; pump_advance(); if(pump_enabled&&x>=0xA00000&&x<0xFF0000) return pump_rd8(x); return MEM[x]; }
static inline uint16_t RD16(uint32_t a){ uint32_t x=a&0xFFFFFF; pump_advance(); if(pump_enabled&&x>=0xA00000&&x<0xFF0000) return pump_rd16(x); return (MEM[x]<<8)|MEM[(x+1)&0xFFFFFF]; }
static inline uint32_t RD32(uint32_t a){ return (RD16(a)<<16)|RD16(a+2); }
static inline void WR8(uint32_t a,uint8_t v){ uint32_t x=a&0xFFFFFF; pump_advance(); if(pump_enabled&&x>=0xA00000&&x<0xFF0000){ pump_wr8(x,v); return; } if(x>=0x200000) MEM[x]=v; }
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
