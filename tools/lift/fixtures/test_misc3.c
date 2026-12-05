#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "misc3.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void unlk_demo(void); extern void cmpib_demo(void); extern void subql_demo(void);
  extern void tas_demo(void); extern void addib_demo(void); extern void cmpiw_demo(void);
  extern void orccr_demo(void); extern void addqw_demo(void); extern void addqw2_demo(void);
  extern void addwd_demo(void); extern void addql_demo(void); extern void addql2_demo(void);
  extern void subqw_demo(void); extern void movep_demo(void); extern void tstw_demo(void);
  // unlk: SP=FP, FP=pop, SP+=4
  memset(&cpu,0,sizeof(cpu));
  cpu.A[6]=0xFFD700; MEM[0xFFD700]=0x12; MEM[0xFFD701]=0x34; MEM[0xFFD702]=0x56; MEM[0xFFD703]=0x78;
  cpu.A[7]=0x0;
  unlk_demo();
  assert(cpu.A[6]==0x12345678);
  assert(cpu.A[7]==0xFFD704);
  // cmpi.b abs.w x2 (flags = last: 0x01 vs 2 -> N=1)
  memset(&cpu,0,sizeof(cpu));
  MEM[0xFFB0E1]=0x01; MEM[0xFFC31C]=0x01;
  cmpib_demo();
  assert(cpu.SR&0x0008);
  assert(!(cpu.SR&0x0004));
  // subq.l An (no flags) + Dn (flags: 0x10-7=9)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2700; cpu.A[1]=0x1000; cpu.D[0]=0x10;
  subql_demo();
  assert(cpu.A[1]==0x0FFF);
  assert(cpu.D[0]==9);
  assert(!(cpu.SR&0x0004));
  // tas.b x2: 0x00->0x80 (Z) then 0x80->0x80 (N)
  memset(&cpu,0,sizeof(cpu));
  MEM[0xFFEB40]=0x00;
  tas_demo();
  assert(MEM[0xFFEB40]==0x80);
  assert(cpu.SR&0x0008);
  assert(!(cpu.SR&0x0004));
  // addi.b imm,disp: 0x10+0x0C=0x1C
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFD600; MEM[0xFFD66B]=0x10;
  addib_demo();
  assert(MEM[0xFFD66B]==0x1C);
  assert(!(cpu.SR&0x0004));
  // cmpi.w (An) x2 (flags = last: 0x1B vs 7 -> positive)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[7]=0xFFFFFF00; MEM[0xFFFF00]=0x00; MEM[0xFFFF01]=0x1B;
  cmpiw_demo();
  assert(!(cpu.SR&0x0004));
  assert(!(cpu.SR&0x0001));
  // ori.b imm,ccr: V bit set
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2700;
  orccr_demo();
  assert((cpu.SR&0xFF)==0x04);
  // addq.w imm,(An) x2
  memset(&cpu,0,sizeof(cpu));
  cpu.A[7]=0xFFFFFF00; MEM[0xFFFF00]=0x00; MEM[0xFFFF01]=0x0F;
  cpu.A[0]=0xFFD800; MEM[0xFFD800]=0x00; MEM[0xFFD801]=0x01;
  addqw_demo();
  assert(RD16(0xFFFFFF00)==0x0010);
  assert(RD16(0xFFD800)==0x0002);
  // addq.w imm,An x3 (no flags)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2700; cpu.A[1]=0x100; cpu.A[0]=0x200; cpu.A[6]=0x300;
  addqw2_demo();
  assert(cpu.A[1]==0x102);
  assert(cpu.A[0]==0x208);
  assert(cpu.A[6]==0x301);
  assert(cpu.SR==0x2700);
  // add.w Dn,disp x2
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=1; cpu.A[0]=0xFFD800; MEM[0xFFD806]=0x00; MEM[0xFFD807]=0x01;
  cpu.D[1]=0x20; cpu.A[5]=0xFFD900; MEM[0xFFD904]=0x00; MEM[0xFFD905]=0x10;
  addwd_demo();
  assert(RD16(0xFFD806)==0x0002);
  assert(RD16(0xFFD904)==0x0030);
  // addq.l (An) + disp
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFDA00; MEM[0xFFDA00]=0x00; MEM[0xFFDA01]=0x00; MEM[0xFFDA02]=0x00; MEM[0xFFDA03]=0x00;
  MEM[0xFFDA08]=0x00; MEM[0xFFDA09]=0x00; MEM[0xFFDA0A]=0x00; MEM[0xFFDA0B]=0x05;
  addql_demo();
  assert(RD32(0xFFDA00)==1);
  assert(RD32(0xFFDA08)==6);
  // addq.l abs.w + Dn (flags = last: FFFFFFFF+1=0, Z=C=X=1)
  memset(&cpu,0,sizeof(cpu));
  MEM[0xFFC4F0]=0x00; MEM[0xFFC4F1]=0x00; MEM[0xFFC4F2]=0x00; MEM[0xFFC4F3]=0x00;
  cpu.D[1]=0xFFFFFFFF;
  addql2_demo();
  assert(RD32(0xFFC4F0)==2);
  assert(cpu.D[1]==0);
  assert(cpu.SR&0x0004);
  assert((cpu.SR&0x0011)==0x0011);
  // subq.w imm,An (no flags)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2700; cpu.A[2]=0x1000;
  subqw_demo();
  assert(cpu.A[2]==0x0FFE);
  assert(cpu.SR==0x2700);
  // movep.w: high byte to ea, low byte to ea+2
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xABCD; cpu.A[0]=0xFFD500;
  movep_demo();
  assert(MEM[0xFFD500]==0xAB);
  assert(MEM[0xFFD502]==0xCD);
  assert(cpu.SR&0x0008);
  // tst.w abs.l (zero -> Z)
  memset(&cpu,0,sizeof(cpu));
  MEM[0xFFBDBA]=0x00; MEM[0xFFBDBB]=0x00;
  tstw_demo();
  assert(cpu.SR&0x0004);
  printf("misc3 PASS\n"); return 0;
}
