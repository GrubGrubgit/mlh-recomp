#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "alu3.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void addl_demo(void); extern void addl2_demo(void); extern void addl3_demo(void);
  extern void orl_demo(void); extern void andl_demo(void); extern void muls_demo(void);
  extern void mulu_demo(void); extern void adda_demo(void); extern void suba_demo(void);
  extern void suba2_demo(void); extern void cmpa_demo(void);
  // add.l Dn,Dn x2 (overflow then plain)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x7FFFFFFF; cpu.D[2]=1; cpu.D[1]=1;
  addl_demo();
  assert(cpu.D[0]==0x80000001);
  assert(cpu.SR&0x0008);
  assert(!(cpu.SR&0x0002));
  // add.l Dn,(An) then sub.l Dn,(An): 0x10+5-5=0x10
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFD000; MEM[0xFFD000]=0x00; MEM[0xFFD001]=0x00; MEM[0xFFD002]=0x00; MEM[0xFFD003]=0x10;
  cpu.D[0]=5;
  addl2_demo();
  assert(RD32(0xFFD000)==0x00000010);
  assert(!(cpu.SR&0x0004));
  // add.l disp,Dn then sub.l disp,Dn: 0x10+0x20-5=0x2B
  memset(&cpu,0,sizeof(cpu));
  cpu.A[6]=0xFFD100; MEM[0xFFD108]=0x00; MEM[0xFFD109]=0x00; MEM[0xFFD10A]=0x00; MEM[0xFFD10B]=0x20;
  cpu.D[1]=0x10; cpu.A[5]=0xFFD200; MEM[0xFFD208]=0x00; MEM[0xFFD209]=0x00; MEM[0xFFD20A]=0x00; MEM[0xFFD20B]=0x05;
  addl3_demo();
  assert(cpu.D[1]==0x2B);
  // or.l imm + Dn,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.D[1]=0x80000000; cpu.D[0]=0x0F0F0F0F;
  orl_demo();
  assert(cpu.D[1]==0xC0000000);
  assert(cpu.D[0]==0xCF0F0F0F);
  assert(cpu.SR&0x0008);
  // and.l imm + neg.l
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xFFFFFFFF;
  andl_demo();
  assert(cpu.D[0]==0xFFFFF001);
  assert(cpu.SR&0x0008);
  // muls.w Dn,Dn + mulu.w disp,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.D[1]=0xFFFFFFFE; cpu.D[2]=3; cpu.A[6]=0xFFD300; MEM[0xFFD2FA]=0x00; MEM[0xFFD2FB]=0x10;
  muls_demo();
  assert(cpu.D[2]==0xFFFFFFFA);
  assert(cpu.D[1]==0x000FFFE0);
  assert(!(cpu.SR&0x0008));
  // mulu.w (An),Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD400; MEM[0xFFD400]=0x00; MEM[0xFFD401]=0xFF; cpu.D[0]=0x0100;
  mulu_demo();
  assert(cpu.D[0]==0x0000FF00);
  // adda.l Dn,An x2
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x100; cpu.A[0]=0xFFD000; cpu.A[5]=0x200;
  adda_demo();
  assert(cpu.A[0]==0xFFD100);
  assert(cpu.A[5]==0x300);
  // suba.l imm + suba.w Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.A[7]=0xFFFFFF00; cpu.D[4]=0x0010;
  suba_demo();
  assert(cpu.A[7]==0xFFFFFED8);
  // suba.w imm + adda.w abs.w
  memset(&cpu,0,sizeof(cpu));
  cpu.A[7]=0xFFFFFF00; cpu.A[0]=0x1000; MEM[0xFFE6AE]=0xFF; MEM[0xFFE6AF]=0xF0;
  suba2_demo();
  assert(cpu.A[7]==0xFFFFFEA4);
  assert(cpu.A[0]==0xFF0);
  // cmpa.w An,An then cmpa.l An,An (equal -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0x0000FFF0; cpu.A[5]=0x100; cpu.A[0]=0x100;
  cmpa_demo();
  assert(cpu.SR&0x0004);
  printf("alu3 PASS\n"); return 0;
}
