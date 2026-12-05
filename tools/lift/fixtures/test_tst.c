#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "tst.c"
int main(void){
  MEM=calloc(1<<24,1);
  // path 1: d0==0 -> beq taken -> store
  memset(&cpu,0,sizeof(cpu)); memset(MEM,0,1<<24);
  cpu.A[5]=0xFFC900; cpu.A[6]=0xFFD000;
  tst_demo();
  assert(MEM[0xFFCFFC]==0 && cpu.SR&0x0004);
  // path 2: d0!=0, mem!=5 -> no store
  memset(&cpu,0,sizeof(cpu)); memset(MEM,0,1<<24);
  cpu.A[5]=0xFFC900; cpu.A[6]=0xFFD000;
  MEM[0xFFCA00]=0x00; MEM[0xFFCA01]=0x00; MEM[0xFFCA02]=0x00; MEM[0xFFCA03]=0x09;
  MEM[0xFFC910]=0x03;
  MEM[0xFFCFFC]=0xAA;
  tst_demo();
  assert(cpu.D[0]==9 && MEM[0xFFCFFC]==0xAA);
  // path 3: d0!=0, mem==5 -> store
  memset(&cpu,0,sizeof(cpu)); memset(MEM,0,1<<24);
  cpu.A[5]=0xFFC900; cpu.A[6]=0xFFD000;
  MEM[0xFFCA00]=0x00; MEM[0xFFCA01]=0x00; MEM[0xFFCA02]=0x00; MEM[0xFFCA03]=0x09;
  MEM[0xFFC910]=0x05;
  tst_demo();
  assert(MEM[0xFFCFFC]==0 && MEM[0xFFCFFF]==0x09);
  printf("tst PASS\n"); return 0;
}
