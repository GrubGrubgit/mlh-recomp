#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v14.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void v14_rec(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=5;
  v14_rec();
  assert(cpu.D[0]==0);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0;
  v14_rec();
  assert(cpu.D[0]==0);
  printf("v14 PASS\n");
  return 0;
}
