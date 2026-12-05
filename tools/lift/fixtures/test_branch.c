#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "branch.c"
int main(void){
  MEM=calloc(1<<24,1);
  // path 1: bit1 set -> skip bset+move
  memset(&cpu,0,sizeof(cpu)); memset(MEM,0,1<<24);
  cpu.A[5]=0xFFC900; MEM[0xFFC907]=0x02;
  timer_start();
  assert(MEM[0xFFC907]==0x02); // untouched
  // path 2: bit1 clear -> bset bit0 + move long from FFCA56
  memset(&cpu,0,sizeof(cpu)); memset(MEM,0,1<<24);
  cpu.A[5]=0xFFC900; MEM[0xFFC907]=0x00;
  MEM[0xFFCA56]=0x12; MEM[0xFFCA57]=0x34; MEM[0xFFCA58]=0x56; MEM[0xFFCA59]=0x78;
  timer_start();
  assert(MEM[0xFFC907]==0x01); // bit0 set
  assert(MEM[0xFFC900]==0x12 && MEM[0xFFC901]==0x34 && MEM[0xFFC902]==0x56 && MEM[0xFFC903]==0x78);
  printf("branch PASS\n"); return 0;
}
