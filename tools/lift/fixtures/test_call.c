#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "call.c"
int main(void){
  MEM=calloc(1<<24,1);
  memset(&cpu,0,sizeof(cpu));
  caller();
  assert(cpu.D[0]==5 && cpu.D[1]==7);
  printf("call PASS\n"); return 0;
}
