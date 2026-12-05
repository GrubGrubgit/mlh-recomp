#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v18.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void v18_movemneg(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xAAAA; cpu.D[1]=0x5555;
  v18_movemneg();
  assert(MEM[0xFFFF00]==0xAA && MEM[0xFFFF01]==0xAA);
  assert(MEM[0xFFFF02]==0x55 && MEM[0xFFFF03]==0x55);
  assert(cpu.D[2]==0xFFFFAAAA);
  assert(cpu.D[3]==0x00005555);
  printf("v18 PASS\n");
  return 0;
}
