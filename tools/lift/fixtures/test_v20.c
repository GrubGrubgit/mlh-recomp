#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v20.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void v20_self(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=3;
  v20_self();
  assert(cpu.D[0]==0);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0;
  v20_self();
  assert(cpu.D[0]==0);
  printf("v20 PASS\n");
  return 0;
}
