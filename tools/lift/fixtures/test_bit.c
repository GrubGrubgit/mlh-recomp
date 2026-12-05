#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "bit.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void andi_demo(void); extern void bitd_demo(void); extern void bitl_demo(void);
  extern void bitm_demo(void); extern void subb_demo(void); extern void addl_demo(void);
  extern void subw_demo(void); extern void eorw_demo(void); extern void movep_demo(void);
  extern void andw_demo(void); extern void andl_demo(void); extern void muls_demo(void);
  extern void roxr_demo(void);
  // andi.b disp + andi.w Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.A[4]=0xFFD000; MEM[0xFFD3A1]=0x0B; cpu.D[0]=0x12FF;
  andi_demo();
  assert(MEM[0xFFD3A1]==0x08);
  assert((cpu.D[0]&0xFFFF)==0x00FF);
  // bclr Dn,disp + bset imm,(An) (flags = last: clear bit was 0 -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[4]=0x03; cpu.A[6]=0xFFD100; MEM[0xFFD0EE]=0xFF;
  cpu.A[0]=0xFFD200; MEM[0xFFD200]=0x00;
  bitd_demo();
  assert(MEM[0xFFD0EE]==0xF7);
  assert(MEM[0xFFD200]==0x80);
  assert(cpu.SR&0x0004);
  // bclr.l imm + dynamic + bset.l dynamic (flags = last: bit1 of 0 clear -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x80000000; cpu.D[3]=0x01; cpu.D[1]=0x01;
  bitl_demo();
  assert(cpu.D[0]==0x02);
  assert(cpu.D[3]==0x00);
  assert(cpu.SR&0x0004);
  // bchg/bclr/btst imm,(An) (final: bit3 of 0 clear -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFD300; MEM[0xFFD300]=0x00;
  bitm_demo();
  assert(MEM[0xFFD300]==0x00);
  assert(cpu.SR&0x0004);
  // sub.b disp,Dn + ind,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD400; MEM[0xFFD406]=0x05; cpu.D[0]=0x10;
  cpu.A[1]=0xFFD500; MEM[0xFFD500]=0x01; cpu.D[1]=0x10;
  subb_demo();
  assert((cpu.D[0]&0xFF)==0x0B);
  assert((cpu.D[1]&0xFF)==0x0F);
  // add.l Dn,disp
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFD600; MEM[0xFFD608]=0x00; MEM[0xFFD609]=0x00; MEM[0xFFD60A]=0x00; MEM[0xFFD60B]=0x10;
  cpu.D[1]=5;
  addl_demo();
  assert(RD32(0xFFD608)==0x15);
  // sub.w abs.w,Dn
  memset(&cpu,0,sizeof(cpu));
  MEM[0xFFC322]=0x00; MEM[0xFFC323]=0x01; cpu.D[2]=0x10;
  subw_demo();
  assert((cpu.D[2]&0xFFFF)==0x0F);
  // eor.w Dn,(An) + Dn,disp (X=N=MSB)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[7]=0xFFFFFF00; MEM[0xFFFF00]=0x0F; MEM[0xFFFF01]=0xF0; cpu.D[1]=0xFF00;
  cpu.A[5]=0xFFD700; MEM[0xFFD704]=0xFF; MEM[0xFFD705]=0xFF; cpu.D[0]=0x0F0F;
  eorw_demo();
  assert(RD16(0xFFFF00)==0xF0F0);
  assert(RD16(0xFFD704)==0xF0F0);
  assert((cpu.SR&0x0018)==0x0018);
  // movep.w load
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD800; MEM[0xFFD800]=0x12; MEM[0xFFD802]=0x34; cpu.D[1]=0xFFFF0000;
  movep_demo();
  assert((cpu.D[1]&0xFFFF)==0x1234);
  assert(!(cpu.SR&0x0008));
  // and.w + or.w Dn,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.D[4]=0x0FF0; cpu.D[2]=0xF0F0;
  andw_demo();
  assert((cpu.D[2]&0xFFFF)==0x0FF0);
  // and.l + eor.l Dn,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.D[1]=0xF0F0F0F0; cpu.D[2]=0x0F0F0F0F; cpu.D[0]=0xFFFFFFFF;
  andl_demo();
  assert(cpu.D[2]==0x00);
  assert(cpu.D[0]==0x0F0F0F0F);
  assert(!(cpu.SR&0x0008));
  // muls.w postinc (3 * -2 = -6, N)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[7]=0xFFFFFF00; MEM[0xFFFF00]=0xFF; MEM[0xFFFF01]=0xFE; cpu.D[0]=3;
  muls_demo();
  assert(cpu.D[0]==0xFFFFFFFA);
  assert(cpu.A[7]==0xFFFFFF02);
  assert(cpu.SR&0x0008);
  // roxr.b #1: 0x01 ror X=0 -> 0x00, X=C=1, Z
  memset(&cpu,0,sizeof(cpu));
  cpu.D[3]=0x01;
  roxr_demo();
  assert((cpu.D[3]&0xFF)==0x00);
  assert((cpu.SR&0x0011)==0x0011);
  assert(cpu.SR&0x0004);
  printf("bit PASS\n"); return 0;
}
