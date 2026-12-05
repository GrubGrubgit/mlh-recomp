#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v15.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void v15_clrhex(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010;
  cpu.A[5]=0x304000;
  MEM[0x3040ab]=0xFF;
  MEM[0x3040d0]=0xFF; MEM[0x3040d1]=0xFF; MEM[0x3040d2]=0xFF; MEM[0x3040d3]=0xFF;
  v15_clrhex();
  assert(MEM[0x3040ab]==0x00);
  assert(MEM[0x3040d0]==0x00 && MEM[0x3040d1]==0x00 && MEM[0x3040d2]==0x00 && MEM[0x3040d3]==0x00);
  assert(cpu.SR==0x0014);
  printf("v15 PASS\n");
  return 0;
}
