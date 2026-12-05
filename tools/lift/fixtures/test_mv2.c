#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "mv2.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void jmp_demo(void); extern void mvl5_demo(void); extern void mvl6_demo(void);
  extern void mvl7_demo(void); extern void mvw6_demo(void); extern void mvw7_demo(void);
  extern void mvb4_demo(void); extern void mvb5_demo(void); extern void mva_demo(void);
  extern void cmpbd_demo(void); extern void cmpl_demo(void);
  // jmp abs.l skips the moveq #9
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0;
  jmp_demo();
  assert(cpu.D[0]==5);
  // move.l disp,abs.w + imm32,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFD000; MEM[0xFFD004]=0xDE; MEM[0xFFD005]=0xAD; MEM[0xFFD006]=0xBE; MEM[0xFFD007]=0xEF;
  mvl5_demo();
  assert(RD32(0xFFC3F2)==0xDEADBEEF);
  assert(cpu.D[3]==0x11111111);
  // move.l imm32,disp + (An),-(An)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[6]=0xFFD100; cpu.A[1]=0xFFD200; cpu.A[7]=0xFFFFFF00;
  MEM[0xFFD200]=0xCA; MEM[0xFFD201]=0xFE; MEM[0xFFD202]=0xBA; MEM[0xFFD203]=0xBE;
  mvl6_demo();
  assert(RD32(0xFFD0F0)==0x0001BAD6);
  assert(cpu.A[7]==0xFFFFFEFC);
  assert(RD32(0xFFFFFEFC)==0xCAFEBABE);
  // move.l disp,disp + An,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.A[2]=0xFFD300; MEM[0xFFD304]=1; MEM[0xFFD305]=2; MEM[0xFFD306]=3; MEM[0xFFD307]=4;
  cpu.A[1]=0xFFD400; cpu.A[5]=0x89ABCDEF;
  mvl7_demo();
  assert(RD32(0xFFD406)==0x01020304);
  assert(cpu.D[0]==0x89ABCDEF);
  // move.w disp,abs.w + abs.w,-(An)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFD500; MEM[0xFFD50A]=0xBE; MEM[0xFFD50B]=0xEF;
  MEM[0xFFC326]=0x12; MEM[0xFFC327]=0x34; cpu.A[7]=0xFFFFFF00;
  mvw6_demo();
  assert(RD16(0xFFC2D0)==0xBEEF);
  assert(cpu.A[7]==0xFFFFFEFE);
  assert(RD16(0xFFFFFEFE)==0x1234);
  // move.w An,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.A[4]=0x12345; cpu.D[3]=0xFFFF0000;
  mvw7_demo();
  assert((cpu.D[3]&0xFFFF)==0x2345);
  assert(!(cpu.SR&0x0008));
  // move.b (An)+,(An)+ + Dn,abs.w
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFD600; MEM[0xFFD600]=0x77; cpu.A[0]=0xFFD700; cpu.D[2]=0x42;
  mvb4_demo();
  assert(MEM[0xFFD700]==0x77);
  assert(cpu.A[1]==0xFFD601); assert(cpu.A[0]==0xFFD701);
  assert(MEM[0xFFEB40]==0x42);
  // move.b disp,-(An) + cmpi.b imm,(An)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD800; MEM[0xFFD80B]=0x99; MEM[0xFFD800]=0x20; cpu.A[7]=0xFFFFFF00;
  mvb5_demo();
  assert(cpu.A[7]==0xFFFFFEFF);
  assert(MEM[0xFFFEFF]==0x99);
  assert(cpu.SR&0x0004);
  // movea.l Dn,An x2
  memset(&cpu,0,sizeof(cpu));
  cpu.D[1]=0xDEADBEEF;
  mva_demo();
  assert(cpu.A[0]==0xDEADBEEF);
  assert(cpu.A[5]==0xDEADBEEF);
  // cmp.b Dn,Dn then (An),Dn (Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=0x10; cpu.D[0]=0x05; cpu.A[5]=0xFFD900; MEM[0xFFD900]=0x05;
  cmpbd_demo();
  assert(cpu.SR&0x0004);
  // cmp.l Dn,Dn then abs.w,Dn (positive, no borrow)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x100; cpu.D[3]=0x100; cpu.D[1]=0x02;
  MEM[0xFFCA56]=0x00; MEM[0xFFCA57]=0x00; MEM[0xFFCA58]=0x00; MEM[0xFFCA59]=0x01;
  cmpl_demo();
  assert(!(cpu.SR&0x0004));
  assert(!(cpu.SR&0x0001));
  assert(!(cpu.SR&0x0008));
  printf("mv2 PASS\n"); return 0;
}
