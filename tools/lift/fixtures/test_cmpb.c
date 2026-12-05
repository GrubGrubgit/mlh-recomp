#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "cmpb.c"
int main(void){
  MEM=calloc(1<<24,1);
  // cmp.b: D0 0x11 vs mem 5 -> nonzero; then vs 0x11 -> Z
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFC800; MEM[0xFFC869]=5; cpu.D[0]=0x11;
  cmpb_demo();
  assert(cpu.SR&0x0004);
  assert(!(cpu.SR&0x0001));
  // cmp.b nonzero paths: D0 3 vs mem 3 -> Z, then 3 vs 0x11 -> N=1 C=1
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFC800; MEM[0xFFC869]=3; cpu.D[0]=3;
  cmpb_demo();
  assert(cpu.SR&0x0008);
  assert(cpu.SR&0x0001);
  // cmp.l disp: equal -> Z; less -> N=1 C=1
  extern void cmpl_demo(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFC800;
  MEM[0xFFC80C]=0x12; MEM[0xFFC80D]=0x34; MEM[0xFFC80E]=0x56; MEM[0xFFC80F]=0x78;
  cpu.D[0]=0x12345678;
  cmpl_demo();
  assert(cpu.SR&0x0004);
  assert(!(cpu.SR&0x0001));
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFC800; cpu.D[0]=0x12345677;
  cmpl_demo();
  assert(cpu.SR&0x0008);
  assert(cpu.SR&0x0001);
  // addq.b abs then disp: 0x41->0x42, 0xFF->0x00 with X=C=1 Z=1
  extern void addqb_demo(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFC800; MEM[0xFFC871]=0xFF; MEM[0xFFC31C]=0x41;
  addqb_demo();
  assert(MEM[0xFFC871]==0x00);
  assert(MEM[0xFFC31C]==0x42);
  assert(cpu.SR&0x0004);
  assert((cpu.SR&0x0011)==0x0011);
  // addq.b no-carry final: disp 0x41->0x42, abs 0x00->0x01
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFC800; MEM[0xFFC871]=0x41; MEM[0xFFC31C]=0x00;
  addqb_demo();
  assert(MEM[0xFFC871]==0x42);
  assert(MEM[0xFFC31C]==0x01);
  assert(!(cpu.SR&0x0004));
  assert(!(cpu.SR&0x0011));
  assert(!(cpu.SR&0x0008));
  printf("cmpb PASS\n"); return 0;
}
