#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v9s.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void s1_demo(void); extern void s2_demo(void); extern void s3_demo(void);
  extern void s4_demo(void); extern void s5_demo(void); extern void s6_demo(void);
  extern void s7_demo(void); extern void s8_demo(void); extern void s9_demo(void);
  extern void s10_demo(void); extern void s11_demo(void); extern void s12_demo(void);
  extern void s13_demo(void);
  // move.l idx,disp + move.l (An),(Am) (flags last-wins: 0xAABBCCDD N=1)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD000; cpu.D[0]=4;
  MEM[0xFFD008]=0x11; MEM[0xFFD009]=0x22; MEM[0xFFD00A]=0x33; MEM[0xFFD00B]=0x44;
  cpu.A[3]=0xFFD100; cpu.A[1]=0xFFD200;
  MEM[0xFFD200]=0xAA; MEM[0xFFD201]=0xBB; MEM[0xFFD202]=0xCC; MEM[0xFFD203]=0xDD;
  cpu.A[2]=0xFFD300;
  s1_demo();
  assert(RD32(0xFFD16A)==0x11223344);
  assert(RD32(0xFFD300)==0xAABBCCDD);
  assert(cpu.SR==0x0008);
  // lsr.w mem x3 (last: 0x0002 -> 0x0001, flags clear)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[6]=0xFFD400; MEM[0xFFD400]=0x80; MEM[0xFFD401]=0x00;
  MEM[0xFFD3F4]=0x00; MEM[0xFFD3F5]=0x01;
  MEM[0xFFC7F4]=0x00; MEM[0xFFC7F5]=0x02;
  s2_demo();
  assert(RD16(0xFFD400)==0x4000);
  assert(RD16(0xFFD3F4)==0x0000);
  assert(RD16(0xFFC7F4)==0x0001);
  assert(cpu.SR==0x0000);
  // cmp.l imm,Dn x3 (last: equal -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[1]=0x800; cpu.D[0]=0x3d70a; cpu.D[2]=0x800000;
  s3_demo();
  assert(cpu.D[1]==0x800);
  assert(cpu.D[0]==0x3d70a);
  assert(cpu.SR==0x0004);
  // move.w abs.l,(An) + move.l imm,abs.l x2 (flags last-wins: 0x40020010)
  memset(&cpu,0,sizeof(cpu));
  MEM[0x1CFEA]=0x12; MEM[0x1CFEB]=0x34; cpu.A[1]=0xFFD500;
  s4_demo();
  assert(RD16(0xFFD500)==0x1234);
  assert(RD32(0xC00004)==0x40020010);
  assert(cpu.SR==0x0000);
  // move.b idx,bare-idx + idx,(An) (flags last-wins: 0x77)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD600; cpu.D[1]=5; MEM[0xFFD605]=0x77;
  cpu.A[1]=0xFFD700; cpu.D[2]=9;
  s5_demo();
  assert(MEM[0xFFD709]==0x77);
  assert(MEM[0xFFD600]==0x77);
  assert(cpu.SR==0x0000);
  // cmpa.l postinc + cmpi.w idx + addi.w disp (flags last-wins: add 0xF0+0xC0, X/C set)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFD800;
  MEM[0xFFD800]=0x00; MEM[0xFFD801]=0x10; MEM[0xFFD802]=0x00; MEM[0xFFD803]=0x00;
  cpu.A[0]=0x00100000; cpu.A[4]=0xFFD900; cpu.D[0]=6;
  MEM[0xFFD90C]=0x00; MEM[0xFFD90D]=0x40;
  cpu.A[5]=0xFFDA00; MEM[0xFFDA14]=0x00; MEM[0xFFDA15]=0xF0;
  s6_demo();
  assert(cpu.A[1]==0xFFD804);
  assert(RD16(0xFFDA14)==0x01B0);
  assert((cpu.SR&0x001F)==0x0000);
  // movea.w idx (sign-extend 0xFFF0) + pea.l abs.l (SR untouched)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2700; cpu.A[0]=0xFFDB00; cpu.D[0]=4;
  MEM[0xFFDB04]=0xFF; MEM[0xFFDB05]=0xF0;
  cpu.A[7]=0xFFFFFF00;
  s7_demo();
  assert(cpu.A[0]==0xFFFFFFF0);
  assert(cpu.A[7]==0xFFFFFEFC);
  assert(RD32(0xFFFFFEFC)==0xC0000080);
  assert(cpu.SR==0x2700);
  // addi.l imm,disp x2 (0xF00+C00=1B00, +2D00=4800, flags clear)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFDC00;
  MEM[0xFFDC10]=0x00; MEM[0xFFDC11]=0x00; MEM[0xFFDC12]=0x0F; MEM[0xFFDC13]=0x00;
  s8_demo();
  assert(RD32(0xFFDC10)==0x00004800);
  assert((cpu.SR&0x001F)==0x0000);
  // muls.w disp (3*-2=-6, N=1) + btst Dn (bit3 set -> Z=0, N survives)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFDD00; MEM[0xFFDD06]=0xFF; MEM[0xFFDD07]=0xFE;
  cpu.D[1]=0x0003; cpu.A[1]=0xFFDE00; MEM[0xFFDE00]=0x08; cpu.D[0]=3;
  s9_demo();
  assert(cpu.D[1]==0xFFFFFFFA);
  assert(cpu.SR==0x0008);
  // move.b postinc,(An) + cmpi.b imm,postinc (equal -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFDF00; MEM[0xFFDF00]=0x55; cpu.A[2]=0xFFE000;
  cpu.A[3]=0xFFE100; MEM[0xFFE100]=0x20;
  s10_demo();
  assert(MEM[0xFFE000]==0x55);
  assert(cpu.A[1]==0xFFDF01);
  assert(cpu.A[3]==0xFFE101);
  assert(cpu.SR==0x0004);
  // move.b postinc,disp + move.w postinc,(An) (flags last-wins: 0xABCD N=1)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFE200; MEM[0xFFE200]=0x42; cpu.A[3]=0xFFE300;
  cpu.A[0]=0xFFE400; MEM[0xFFE400]=0xAB; MEM[0xFFE401]=0xCD; cpu.A[1]=0xFFE500;
  s11_demo();
  assert(MEM[0xFFE311]==0x42);
  assert(cpu.A[5]==0xFFE201);
  assert(RD16(0xFFE500)==0xABCD);
  assert(cpu.A[0]==0xFFE402);
  assert(cpu.SR==0x0008);
  // tst.l abs.l + cmpa.w abs.w + not.w disp + move.b abs.w,disp (last: 0x99 N=1)
  memset(&cpu,0,sizeof(cpu));
  MEM[0xA10008]=0x00; MEM[0xA10009]=0x00; MEM[0xA1000A]=0x00; MEM[0xA1000B]=0x00;
  cpu.A[0]=0x00300000; MEM[0xFFBD8E]=0x10; MEM[0xFFBD8F]=0x00;
  cpu.A[6]=0xFFE600; MEM[0xFFE5F0]=0xF0; MEM[0xFFE5F1]=0x0F;
  MEM[0xFFE784]=0x99;
  s12_demo();
  assert(RD16(0xFFE5F0)==0x0FF0);
  assert(MEM[0x0030001F]==0x99);
  assert(cpu.SR==0x0008);
  // sub.w idx,Dn (0x0A-0x05=5, flags clear)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD000; cpu.D[2]=8; MEM[0xFFD00C]=0x00; MEM[0xFFD00D]=0x05;
  cpu.D[1]=0x000A;
  s13_demo();
  assert(cpu.D[1]==5);
  assert(cpu.SR==0);
  printf("v9s PASS\n");
  return 0;
}
