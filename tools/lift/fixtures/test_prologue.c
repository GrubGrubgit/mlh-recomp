#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "prologue.c"
int main(void){
  MEM=calloc(1<<24,1);
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFC900; cpu.A[7]=0xFFFFFF00;
  cpu.D[0]=0xDEAD0000; cpu.D[1]=0xBEEF0000;
  prologue_demo();
  assert(cpu.A[5]==0xFFC900);   // popped back
  assert(cpu.A[7]==0xFFFFFF00); // stack balanced
  assert(cpu.D[0]==0xDEAD0007);
  assert(cpu.D[1]==0xBEEF0007);
  printf("prologue PASS\n"); return 0;
}
