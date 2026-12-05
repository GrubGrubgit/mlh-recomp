#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "byte.c"
int main(void){
  MEM=calloc(1<<24,1);
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFC900; cpu.D[0]=0xAABBCC07; cpu.D[1]=0xDDDDDD00;
  MEM[0xFFCA00]=0x81;
  byte_demo();
  assert(cpu.D[1]==0xDDDDDD07);
  assert(cpu.D[2]==0x00000081);
  assert((cpu.SR&0x0008)!=0 && (cpu.SR&0x0004)==0);
  assert(MEM[0xFFCA02]==0x81);
  printf("byte PASS\n"); return 0;
}
