#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "balu.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void addb2_demo(void); extern void subb1_demo(void); extern void subb2_demo(void);
  extern void addw_demo(void); extern void subw1_demo(void); extern void subw2_demo(void);
  extern void btst_demo(void); extern void lea_demo(void); extern void misc2_demo(void);
  // add.b Dn + imm: 1+2=3, 3+0x2D=0x30, no carry
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=1; cpu.D[1]=2;
  addb1_demo();
  assert((cpu.D[0]&0xFF)==0x30);
  assert(!(cpu.SR&0x0011));
  assert(!(cpu.SR&0x0004));
  // add.b carry: 0xFF+0x2D wraps, X=C=1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xFF; cpu.D[1]=0;
  addb1_demo();
  assert((cpu.D[0]&0xFF)==0x2C);
  assert((cpu.SR&0x0011)==0x0011);
  // add.b disp + abs: 5+0x10=0x15, +0x20=0x35
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFC800; MEM[0xFFC806]=0x10; MEM[0xFFB0E7]=0x20; cpu.D[0]=5;
  addb2_demo();
  assert((cpu.D[0]&0xFF)==0x35);
  assert(!(cpu.SR&0x0011));
  // sub.b Dn + abs: 0x10-0x03=0x0D; 0x30-0x05=0x2B
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x10; cpu.D[1]=0x03; cpu.D[2]=0x30; MEM[0xFFBD7A]=0x05;
  subb1_demo();
  assert((cpu.D[0]&0xFF)==0x0D);
  assert((cpu.D[2]&0xFF)==0x2B);
  assert(!(cpu.SR&0x0011));
  // sub.b borrow: 0x03-0x10 and 0x00-0x01 -> X=C=1 N=1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x03; cpu.D[1]=0x10; cpu.D[2]=0x00; MEM[0xFFBD7A]=0x01;
  subb1_demo();
  assert((cpu.D[0]&0xFF)==0xF3);
  assert((cpu.D[2]&0xFF)==0xFF);
  assert((cpu.SR&0x0011)==0x0011);
  assert(cpu.SR&0x0008);
  // sub.b Dn->disp: 0x50-0x10=0x40 in place
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFC800; MEM[0xFFC86B]=0x50; cpu.D[0]=0x10;
  subb2_demo();
  assert(MEM[0xFFC86B]==0x40);
  assert(!(cpu.SR&0x0011));
  // add.w postinc: 5+0x10=0x15, SP+=2
  memset(&cpu,0,sizeof(cpu));
  cpu.A[7]=0xFFFFFF00; MEM[0xFFFF00]=0x00; MEM[0xFFFF01]=0x10; cpu.D[0]=5;
  addw_demo();
  assert((cpu.D[0]&0xFFFF)==0x0015);
  assert(cpu.A[7]==0xFFFFFF02);
  assert(!(cpu.SR&0x0011));
  // sub.w postinc + ind: 0x20-0x10=0x10; 0x10-0x05=0x0B
  memset(&cpu,0,sizeof(cpu));
  cpu.A[7]=0xFFFFFF00; MEM[0xFFFF00]=0x00; MEM[0xFFFF01]=0x10;
  cpu.D[0]=0x20; cpu.A[0]=0xFFC800; MEM[0xFFC800]=0x00; MEM[0xFFC801]=0x05;
  subw1_demo();
  assert((cpu.D[0]&0xFFFF)==0x000B);
  assert(cpu.A[7]==0xFFFFFF02);
  assert(!(cpu.SR&0x0011));
  // sub.w Dn->disp + Dn->ind: 0x10-0x03=0x0D; 0x20-0x03=0x1D
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=3; cpu.A[5]=0xFFC800; MEM[0xFFC80E]=0x00; MEM[0xFFC80F]=0x10;
  cpu.A[1]=0xFFC900; MEM[0xFFC900]=0x00; MEM[0xFFC901]=0x20;
  subw2_demo();
  assert(RD16(0xFFC80E)==0x000D);
  assert(RD16(0xFFC900)==0x001D);
  assert(!(cpu.SR&0x0011));
  // btst.l: bit6 set -> Z=0; dynamic bit3 of 0x08 set -> Z=0
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x40; cpu.D[1]=3; cpu.D[3]=0x08;
  btst_demo();
  assert(!(cpu.SR&0x0004));
  // btst.l clear: 0x00 bit6 -> Z=1; dyn bit3 of 0x00 -> Z=1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x00; cpu.D[1]=3; cpu.D[3]=0x00;
  btst_demo();
  assert(cpu.SR&0x0004);
  // lea ind + pc: A0=A4; A3=target
  memset(&cpu,0,sizeof(cpu));
  cpu.A[4]=0x12345678;
  lea_demo();
  assert(cpu.A[0]==0x12345678);
  assert(cpu.A[3]==0xB874);
  // addq.l An (no flags) + cmp.w ind: 0x100+8; 0x07 vs 0x07 -> Z
  memset(&cpu,0,sizeof(cpu));
  cpu.A[4]=0x100; cpu.SR=0x2700; cpu.A[0]=0xFFC800;
  MEM[0xFFC800]=0x00; MEM[0xFFC801]=0x07; cpu.D[0]=0x07;
  misc2_demo();
  assert(cpu.A[4]==0x108);
  assert(cpu.SR==0x2704);
  printf("balu PASS\n"); return 0;
}
