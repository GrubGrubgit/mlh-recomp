#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "leaf.c"
int main(void){
  MEM=calloc(1<<24,1);
  memset(MEM,0,1<<24); memset(&cpu,0,sizeof(cpu)); cpu.SR=0x0010; cpu.D[0]=0x1234;
  power_play_seconds();
  assert(MEM[0xFFB07C]==0x12 && MEM[0xFFB07D]==0x34);
  assert((cpu.SR&0x0004)==0 && (cpu.SR&0x0008)==0 && (cpu.SR&0x0003)==0 && (cpu.SR&0x0010));
  memset(&cpu,0,sizeof(cpu)); cpu.D[0]=0; power_play_seconds();
  assert((cpu.SR&0x0004)!=0);
  memset(&cpu,0,sizeof(cpu)); cpu.D[0]=0x8000; power_play_seconds();
  assert((cpu.SR&0x0008)!=0);
  printf("leaf PASS\n"); return 0;
}
