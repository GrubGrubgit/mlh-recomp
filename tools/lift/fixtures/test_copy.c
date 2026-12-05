#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "copy.c"
int main(void){
  MEM=calloc(1<<24,1);
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFC900; cpu.D[0]=0x11112222;
  MEM[0xFFCA00]=0xAB; MEM[0xFFCA01]=0xCD;
  copy_demo();
  assert(cpu.D[1]==0x00002222);
  assert(cpu.D[2]==0x0000ABCD);
  assert(MEM[0xFFCA02]==0xAB && MEM[0xFFCA03]==0xCD);
  assert(MEM[0xFFFFE0]==0x00 && MEM[0xFFFFE1]==0xFF);
  printf("copy PASS\n"); return 0;
}
