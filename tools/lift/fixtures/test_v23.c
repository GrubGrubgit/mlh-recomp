#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v23.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void caller23a(void); extern void caller23b(void);
  // label-form sized bsr mid-function: callee runs AND caller continues
  memset(&cpu,0,sizeof(cpu));
  caller23a();
  assert(cpu.D[0]==5 && cpu.D[1]==7);
  // abs-form sized bsr mid-function ($2000 -> sub23abs via names csv)
  memset(&cpu,0,sizeof(cpu));
  caller23b();
  assert(cpu.D[2]==9 && cpu.D[3]==0xb);
  printf("v23 PASS\n"); return 0;
}
