#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v17.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void v17_alu(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010;
  cpu.A[0]=0x304000; cpu.D[2]=0x1234;
  MEM[0x304000]=0x0F; MEM[0x304001]=0xF0;
  cpu.A[1]=0x304100; cpu.D[1]=0x07;
  MEM[0x3040FF]=0x50;
  v17_alu();
  assert(MEM[0x304000]==0x1F && MEM[0x304001]==0xF4);
  assert(cpu.A[1]==0x3040FF);
  assert(MEM[0x3040FF]==0x49);
  assert(cpu.SR==0x0000);
  printf("v17 PASS\n");
  return 0;
}
