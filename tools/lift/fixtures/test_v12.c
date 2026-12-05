#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v12.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void v12_idxload(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010;
  cpu.A[1]=0x304000; cpu.D[0]=0x10; cpu.A[0]=0x305000;
  cpu.A[2]=0x306000; cpu.D[1]=0x20; cpu.A[3]=0x307000;
  MEM[0x304010]=0xBE; MEM[0x304011]=0xEF;
  MEM[0x306020]=0x12; MEM[0x306021]=0x34;
  v12_idxload();
  assert(MEM[0x305000]==0xBE && MEM[0x305001]==0xEF);
  assert(MEM[0x307000]==0x12 && MEM[0x307001]==0x34);
  assert(cpu.A[0]==0x305000 && cpu.A[3]==0x307000);
  assert(cpu.SR==0x0010);
  printf("v12 PASS\n");
  return 0;
}
