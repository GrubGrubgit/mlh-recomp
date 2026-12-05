#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "movem.c"
int main(void){
  MEM=calloc(1<<24,1);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[4]=0x11111111; cpu.A[5]=0xFFC900; cpu.A[7]=0xFFFFFF00;
  movem_demo();
  // stored ascending then loaded into d6/a4
  assert(cpu.D[6]==0x11111111 && cpu.A[4]==0xFFC900);
  assert(cpu.A[7]==0xFFFFFF00);
  // word form with sign extension
  memset(&cpu,0,sizeof(cpu)); memset(MEM,0,1<<24);
  cpu.A[7]=0xFFFFFF00; cpu.D[0]=0xFFFF8001; cpu.D[1]=0x00007FFF;
  extern void movemw_demo(void);
  movemw_demo();
  assert(cpu.D[0]==0xFFFF8001 && cpu.D[1]==0x00007FFF);
  assert(cpu.A[7]==0xFFFFFF00);
  printf("movem PASS\n"); return 0;
}
