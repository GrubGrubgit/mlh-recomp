#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "cmp.c"
int main(void){
  MEM=calloc(1<<24,1);
  // path 1: N=1 -> skip eori, clr runs
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFC900; cpu.D[0]=0; cpu.A[5]=0xFFD000;
  MEM[0xFFD000]=0x7F;
  cmp_demo();
  assert(MEM[0xFFD000]==0x7F); // eori skipped
  assert(MEM[0xFFC900]==0 && MEM[0xFFC903]==0 && cpu.A[0]==0xFFC904);
  // path 2: Z=1 -> eori runs (0x7F^3=0x7C), clr runs
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFFF8005; cpu.A[5]=0xFFD000;
  MEM[0xFFD000]=0x7F;
  MEM[0xFF8005]=0xAA; MEM[0xFF8006]=0xBB;
  cmpi_demo();
  assert(MEM[0xFFD000]==0x7C);
  assert(MEM[0xFF8005]==0 && cpu.A[0]==0xFFFF8009);
  printf("cmp PASS\n"); return 0;
}
