#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "arith.c"
int main(void){
  MEM=calloc(1<<24,1);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[1]=5;
  arith_demo();
  assert(cpu.D[0]==5 && cpu.D[1]==0x21);
  assert(cpu.SR&0x0004); // cmp eq set Z
  // carry check: 0xFFFF+1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xFFFF;
  extern void carry_demo(void);
  carry_demo();
  assert(cpu.D[0]==0 && (cpu.SR&0x0011)==0x0011 && (cpu.SR&0x0004));
  printf("arith PASS\n"); return 0;
}
