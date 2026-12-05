#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v19.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void v19_movemnd(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.A[6]=0x304000;
  cpu.D[0]=0xAAAA; cpu.D[1]=0x5555;
  v19_movemnd();
  assert(MEM[0x303FF2]==0xAA && MEM[0x303FF3]==0xAA);
  assert(MEM[0x303FF4]==0x55 && MEM[0x303FF5]==0x55);
  assert(cpu.D[2]==0xFFFFAAAA);
  assert(cpu.D[3]==0x00005555);
  printf("v19 PASS\n");
  return 0;
}
