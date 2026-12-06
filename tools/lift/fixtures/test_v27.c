#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v27.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void moveal_imm_full32(void);
  memset(&cpu,0,sizeof(cpu));
  moveal_imm_full32();
  assert(cpu.D[0]==0x44444444);
  assert(cpu.D[1]==0x66666666);
  assert(cpu.D[2]==0x55555555);
  assert(cpu.D[3]==0xFFFF0000);
  puts("v27 PASS"); return 0;
}
