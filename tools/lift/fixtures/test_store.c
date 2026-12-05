#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "store.c"
int main(void){
  MEM=calloc(1<<24,1);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x1234; cpu.A[0]=0xDEADBEEF;
  store_demo();
  // move.l overwrote the earlier move.w bytes: DE AD BE EF at FFFE..FFFF
  assert(MEM[0xFFFFEE]==0xDE && MEM[0xFFFFEF]==0xAD);
  assert(MEM[0xFFFFF0]==0xBE && MEM[0xFFFFF1]==0xEF);
  assert(cpu.A[0]==0xFFC900);
  assert(MEM[0xFFC904]==0x00 && MEM[0xFFC905]==0x07);
  assert(cpu.D[1]==0x09);
  printf("store PASS\n"); return 0;
}
