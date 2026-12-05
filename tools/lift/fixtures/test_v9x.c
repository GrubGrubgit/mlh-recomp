#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v9x.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void x_disp(void); extern void x_c0(void); extern void x_c1(void);
  // dispatch d0=0 -> x_c0 (moveq #$11)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0;
  x_disp();
  assert(cpu.D[0]==0x11);
  assert(cpu.SR==0x0000);
  // dispatch d0=0x10 -> x_c1: rol/and/ori/ori/moveb chain
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010;
  cpu.D[0]=0x10; cpu.D[1]=4; cpu.D[3]=6;
  cpu.A[2]=0x5000; cpu.A[6]=0x300000; cpu.A[0]=0x300000;
  MEM[0x500A]=0xFF; MEM[0x500B]=0x0F;
  MEM[0x30004A]=0x01;
  MEM[0x304FAA]=0x40;
  MEM[0xFFE786]=0x55;
  x_disp();
  assert(cpu.D[0]==0x0C);
  assert(MEM[0x30004A]==0xC9);
  assert(MEM[0x304FAA]==0xF4);
  assert(MEM[0x300006]==0x55);
  assert(cpu.SR==0x0010);
  // unknown dispatch target is a silent no-op
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x20;
  x_disp();
  assert(cpu.D[0]==0x20);
  printf("v9x PASS\n");
  return 0;
}
