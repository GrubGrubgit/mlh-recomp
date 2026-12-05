#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v9u.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void u_call(void); extern void u_t1(void); extern void u_t2(void);
  extern void u_idx(void); extern void u_def(void); extern void u_jmp(void);
  // indirect jsr then tail jmp (t1 sets 0x11, t2 overwrites 0x22)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0;
  u_call();
  assert(cpu.D[0]==0x22);
  assert(cpu.SR==0x0000);
  // indexed-indirect jsr via table (0x3004 -> 0x1000 -> t1)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0x3000; cpu.D[0]=4;
  MEM[0x3004]=0x00; MEM[0x3005]=0x00; MEM[0x3006]=0x10; MEM[0x3007]=0x00;
  u_idx();
  assert(cpu.D[0]==0x11);
  // unknown dispatch target is a silent no-op
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x33;
  u_def();
  assert(cpu.D[0]==0x33);
  // static pc tail-call lands in t2
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0;
  u_jmp();
  assert(cpu.D[0]==0x22);
  printf("v9u PASS\n");
  return 0;
}
