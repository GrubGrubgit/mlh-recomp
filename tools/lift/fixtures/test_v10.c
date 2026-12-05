#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v10.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void w_main(void); extern void w_tail(void); extern void w_cond(void); extern void w_sw(void);
  // jsr across entries
  memset(&cpu,0,sizeof(cpu));
  w_main();
  assert(cpu.D[0]==7);
  // tail entry falls into cross-entry bra call
  memset(&cpu,0,sizeof(cpu));
  w_tail();
  assert(cpu.D[0]==6);
  // cross-entry conditional taken
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=1;
  w_cond();
  assert(cpu.D[0]==9);
  // cross-entry conditional fallthrough
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=2;
  w_cond();
  assert(cpu.D[0]==0);
  // local dispatch switch
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0;
  w_sw();
  assert(cpu.D[0]==0x11);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x10;
  w_sw();
  assert(cpu.D[0]==0x22);
  printf("v10 PASS\n");
  return 0;
}
