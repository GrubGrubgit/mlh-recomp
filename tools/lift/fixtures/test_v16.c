#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v16.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void v16_movempc(void);
  memset(&cpu,0,sizeof(cpu));
  MEM[0x304100]=0xBE; MEM[0x304101]=0xEF;
  MEM[0x304102]=0x12; MEM[0x304103]=0x34;
  MEM[0x304200]=0x11; MEM[0x304201]=0x22; MEM[0x304202]=0x33; MEM[0x304203]=0x44;
  MEM[0x304204]=0x55; MEM[0x304205]=0x66; MEM[0x304206]=0x77; MEM[0x304207]=0x88;
  v16_movempc();
  assert(cpu.D[0]==0xFFFFBEEF);
  assert(cpu.D[1]==0x00001234);
  assert(cpu.D[2]==0x11223344);
  assert(cpu.D[3]==0x55667788);
  printf("v16 PASS\n");
  return 0;
}
