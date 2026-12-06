#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v26.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void sr_set(void); extern void usp_roundtrip(void);
  memset(&cpu,0,sizeof(cpu));
  sr_set();
  assert(cpu.SR==0x2700);
  memset(&cpu,0,sizeof(cpu));
  usp_roundtrip();
  assert(cpu.A[6]==0x40 && cpu_usp==0x40);
  extern void reset_tails_alu(void); extern void reset_tails_ror(void);
  memset(&cpu,0,sizeof(cpu));
  reset_tails_alu();
  assert(cpu.A[0]==0x123456B8 && cpu.A[2]==0xFF0004);
  assert(cpu.D[2]==0x400000E4);
  assert((cpu.SR&0x1F)==0x19);
  memset(&cpu,0,sizeof(cpu));
  reset_tails_ror();
  assert((cpu.D[1]&0xFF)==0xC0);
  assert((cpu.SR&0x1F)==0x09);
  puts("v26 PASS"); return 0;
}
