#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v11.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void v11_suba(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010;
  cpu.A[0]=0x12345678; cpu.A[1]=0x1000; cpu.A[2]=0x2000;
  cpu.A[4]=0x5000; cpu.D[3]=0x30;
  v11_suba();
  assert(cpu.A[0]==0);
  assert(cpu.A[2]==0x1000);
  assert(cpu.A[4]==0x5000-0x30);
  assert(cpu.A[1]==0x1000);
  assert(cpu.SR==0x0010);
  printf("v11 PASS\n");
  return 0;
}
