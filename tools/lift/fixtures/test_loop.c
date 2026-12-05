#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "loop.c"
int main(void){
  MEM=calloc(1<<24,1);
  memset(&cpu,0,sizeof(cpu));
  loop_demo();
  assert(cpu.D[1]==4 && cpu.D[0]==0xFFFF);
  printf("loop PASS\n"); return 0;
}
