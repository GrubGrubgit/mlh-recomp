#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v9v.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void v_d1(void); extern void v_d2(void); extern void v_d3(void);
  extern void v_d4(void);
  // divu imm x2 (last: 65537/2=32768 r1, N=1)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=100; cpu.D[1]=65537;
  v_d1();
  assert(cpu.D[0]==10);
  assert(cpu.D[1]==0x00018000);
  assert(cpu.SR==0x0008);
  // divu zero-quotient + reg-reg (1000/7=142 r6, flags clear)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[4]=5; cpu.D[3]=7; cpu.D[2]=1000;
  v_d2();
  assert(cpu.D[4]==0x00050000);
  assert(cpu.D[2]==0x0006008E);
  assert(cpu.SR==0x0000);
  // divu overflow + zero-divisor with X (both: Dn unchanged, V set, X kept)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010; cpu.D[4]=0x00010000; cpu.D[5]=0x12345678;
  v_d3();
  assert(cpu.D[4]==0x00010000);
  assert(cpu.D[5]==0x12345678);
  assert(cpu.SR==0x0012);
  // divs normal + overflow + zero-divisor (N survives from op1: final 0x000A)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[4]=0xFFFFFFF9; cpu.D[2]=2;
  cpu.D[5]=0x00080000; cpu.D[3]=1;
  cpu.D[6]=0xABCDEF01; cpu.D[7]=0;
  v_d4();
  assert(cpu.D[4]==0xFFFFFFFD);
  assert(cpu.D[5]==0x00080000);
  assert(cpu.D[6]==0xABCDEF01);
  assert(cpu.SR==0x000A);
  printf("v9v PASS\n");
  return 0;
}
