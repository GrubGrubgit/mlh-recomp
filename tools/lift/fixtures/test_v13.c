#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v13.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void v13_bitmem(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010;
  cpu.A[5]=0x304000;
  MEM[0x304004]=0x02;
  MEM[0x304008]=0x80;
  v13_bitmem();
  assert(MEM[0x304004]==0x00);
  assert(MEM[0x304008]==0x00);
  assert(cpu.SR==0x0014);
  printf("v13 PASS\n");
  return 0;
}
