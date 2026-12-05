#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "ea.c"
int main(void){
  MEM=calloc(1<<24,1);
  // link.w a6,#$fff2: push A6, A6=old SP, SP-=14
  memset(&cpu,0,sizeof(cpu));
  cpu.A[6]=0x12345678; cpu.A[7]=0xFFFFFF00;
  link_demo();
  assert(cpu.A[7]==0xFFFFFEEE);
  assert(cpu.A[6]==0xFFFFFEFC);
  assert(RD32(0xFFFFFEFC)==0x12345678);
  // bset abs: -$3599.w -> 0xFFCA67 bit5; bset.l d3; bset d4,disp; clr.w disp
  memset(&cpu,0,sizeof(cpu));
  MEM[0xFFCA67]=0x00; cpu.D[3]=0x00; cpu.D[4]=5;
  cpu.A[6]=0xFFC800; MEM[0xFFC7EE]=0x00;
  cpu.A[5]=0xFFC800;
  MEM[0xFFC804]=0x12; MEM[0xFFC805]=0x34;
  bitabs_demo();
  assert(MEM[0xFFCA67]==0x20);
  assert(cpu.D[3]==0x01);
  assert(MEM[0xFFC7EE]==0x20);
  assert(RD16(0xFFC804)==0x0000);
  assert(cpu.SR&0x0004);
  // preset-bits path: memory/Dn unchanged when bit already set
  memset(&cpu,0,sizeof(cpu));
  MEM[0xFFCA67]=0x20; cpu.D[3]=0x01; cpu.D[4]=5;
  cpu.A[6]=0xFFC800; MEM[0xFFC7EE]=0x20;
  cpu.A[5]=0xFFC800;
  MEM[0xFFC804]=0x00; MEM[0xFFC805]=0x00;
  bitabs_demo();
  assert(MEM[0xFFCA67]==0x20);
  assert(cpu.D[3]==0x01);
  assert(RD16(0xFFC804)==0x0000);
  printf("ea PASS\n"); return 0;
}
