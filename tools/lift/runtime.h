#ifndef MLH_RUNTIME_H
#define MLH_RUNTIME_H
#include <stdint.h>
#include <stdio.h>
// Explicit 68k CPU state (static lift, portable C). Field names match interp cpu (d/a/sr) via macros.
typedef struct { uint32_t D[8]; uint32_t A[8]; uint32_t PC; uint16_t SR; long cycles; } cpu_t;
extern cpu_t cpu;
extern uint8_t *MEM;
static inline uint8_t RD8(uint32_t a){ return MEM[a & 0xFFFFFF]; }
static inline uint16_t RD16(uint32_t a){ return (MEM[a&0xFFFFFF]<<8)|MEM[(a+1)&0xFFFFFF]; }
static inline uint32_t RD32(uint32_t a){ return (RD16(a)<<16)|RD16(a+2); }
static inline void WR8(uint32_t a,uint8_t v){ if((a&0xFFFFFF)>=0x200000) MEM[a&0xFFFFFF]=v; }
static inline void WR16(uint32_t a,uint16_t v){ WR8(a,v>>8); WR8(a+1,v&0xFF); }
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
#endif
