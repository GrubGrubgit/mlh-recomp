#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "logic.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void orw_demo(void); extern void eorw_demo(void);
  extern void mulu_demo(void); extern void scc_demo(void); extern void miscc_demo(void);
  // and.w #$ff: 0x12FF & 0xFF = 0xFF, X preserved, V=C=0
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xAB12FF; cpu.SR=0x0013;
  andw_demo();
  assert(cpu.D[0]==0xAB00FF);
  assert(cpu.SR&0x0010);
  assert(!(cpu.SR&0x0003));
  // and.w zero: 0x1200 & 0xFF = 0, Z=1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x1200; cpu.SR=0x0000;
  andw_demo();
  assert((cpu.D[0]&0xFFFF)==0x0000);
  assert(cpu.SR&0x0004);
  // or.w imm + abs: 0x0F|0x60=0x6F; 0xF0|mem(0xF00F>>RD16?) computed below
  memset(&cpu,0,sizeof(cpu));
  cpu.D[3]=0x0F; cpu.D[0]=0x00F0; cpu.SR=0x0010;
  MEM[0xFFCA5C]=0xF0; MEM[0xFFCA5D]=0x0F;
  orw_demo();
  assert((cpu.D[3]&0xFFFF)==0x006F);
  assert((cpu.D[0]&0xFFFF)==0xF0FF);
  assert(cpu.SR&0x0008);
  assert(cpu.SR&0x0010);
  // eori.w: 0xFF ^ 0x80 = 0x7F, X cleared (MSB 0), V=C=0
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x00FF; cpu.D[4]=0xFF00; cpu.D[5]=0x1234; cpu.SR=0x0010;
  eorw_demo();
  assert((cpu.D[0]&0xFFFF)==0x007F);
  // eor.w d4,d5: 0x1234 ^ 0xFF00 = 0xED34, X=N=1
  assert((cpu.D[5]&0xFFFF)==0xED34);
  assert(cpu.SR&0x0018);
  assert(!(cpu.SR&0x0003));
  // mulu.w reg: 100 * 3 = 300, X preserved
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=100; cpu.D[2]=3; cpu.SR=0x0010;
  mulu_demo();
  assert(cpu.D[2]==300);
  // mulu.w imm: 100 * 0x2D(45) = 4500
  assert(cpu.D[0]==4500);
  assert(!(cpu.SR&0x0004));
  // mulu.w zero: Z=1, X preserved
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0; cpu.D[2]=5; cpu.SR=0x0010;
  mulu_demo();
  assert(cpu.D[2]==0);
  assert(cpu.SR&0x0004);
  assert(cpu.SR&0x0010);
  // sne/smi true paths: Z=0 -> 0xFF; N=1 -> 0xFF
  memset(&cpu,0,sizeof(cpu));
  cpu.D[3]=0xAB0000; cpu.D[4]=0xCD0000; cpu.SR=0x0008;
  scc_demo();
  assert(cpu.D[3]==0xAB00FF);
  assert(cpu.D[4]==0xCD00FF);
  // false paths: Z=1 -> 0x00; N=0 -> 0x00
  memset(&cpu,0,sizeof(cpu));
  cpu.D[3]=0xAB0000; cpu.D[4]=0xCD0000; cpu.SR=0x0004;
  scc_demo();
  assert(cpu.D[3]==0xAB0000);
  assert(cpu.D[4]==0xCD0000);
  // andi ccr + dynamic btst: SR 0x27FF & 0x1B -> 0x271B; bit3 set -> Z=0
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x27FF; cpu.D[4]=3; cpu.A[6]=0xFFC800; MEM[0xFFC7EE]=0x08;
  miscc_demo();
  assert(cpu.SR==0x271B);
  assert(!(cpu.SR&0x0004));
  // btst clear: bit3 of 0x00 -> Z=1
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2700; cpu.D[4]=3; cpu.A[6]=0xFFC800; MEM[0xFFC7EE]=0x00;
  miscc_demo();
  assert(cpu.SR&0x0004);
  printf("logic PASS\n"); return 0;
}
