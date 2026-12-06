#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "clear.c"
int main(void){
  MEM=calloc(1<<24,1);
  memset(&cpu,0,sizeof(cpu));
  memset(MEM+0xFFB056,0xFF,8);
  cpu.SR=0x0010; // X set, must survive CLR
  hold_timers_clear();
  assert(MEM[0xFFB056]==0 && MEM[0xFFB057]==0 && MEM[0xFFB058]==0 && MEM[0xFFB059]==0);
  assert(MEM[0xFFB05A]==0 && MEM[0xFFB05B]==0 && MEM[0xFFB05C]==0 && MEM[0xFFB05D]==0);
  assert(cpu.A[0]==0xFFFFB05A); // v30 HW sign-extend
  assert((cpu.SR&0x0004)!=0 && (cpu.SR&0x0008)==0 && (cpu.SR&0x0003)==0 && (cpu.SR&0x0010));
  printf("clear PASS\n"); return 0;
}
