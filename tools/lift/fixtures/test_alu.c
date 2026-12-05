#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "alu.c"
int main(void){
  MEM=calloc(1<<24,1);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x20; cpu.D[1]=0xFFFF0003; cpu.A[5]=0xFFC900;
  MEM[0xFFC900]=0x7F;
  alu_demo();
  assert(cpu.D[0]==0x0D && cpu.D[1]==0xFFFF000C);
  assert(MEM[0xFFC900]==0x00);
  assert((cpu.SR&0x001F)==0x0004); // X=0 C=0 Z=1 N=0 V=0
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=3;
  borrow_demo();
  assert(cpu.D[0]==0xFFFE && (cpu.SR&0x0011)==0x0011 && (cpu.SR&0x0008));
  // shift carry: lsr.w #1 of 1 -> 0, C=X=1, Z=1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=1;
  extern void shr_demo(void);
  shr_demo();
  assert(cpu.D[0]==0 && (cpu.SR&0x0015)==0x0015);
  printf("alu PASS\n"); return 0;
}
