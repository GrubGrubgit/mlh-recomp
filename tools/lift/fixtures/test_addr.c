#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "addr.c"
int main(void){
  MEM=calloc(1<<24,1);
  // movea.w: imm 0; An->An sign-extended; disp word; abs word
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFC800;
  MEM[0xFFC83A]=0xFF; MEM[0xFFC83B]=0x80;
  MEM[0xFFC2BA]=0x12; MEM[0xFFC2BB]=0x34;
  moveaw_demo();
  assert(cpu.A[0]==0xFFFFFF80);
  assert(cpu.A[4]==0xFFFFC800);
  assert(cpu.A[5]==0x00001234);
  // adda.w/adda.w-imm: no flags touched
  extern void adda_demo(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0x1000; cpu.D[2]=0xFFFFFFFF; cpu.A[0]=0x100; cpu.SR=0x1234;
  adda_demo();
  assert(cpu.A[5]==0x00000FFF);
  assert(cpu.A[0]==0x000005AA);
  assert(cpu.SR==0x1234);
  assert(cpu.D[2]==0xFFFFFFFF);
  // cmpa.w disp equal -> Z; cmpa.l abs less -> N=1 C=1
  extern void cmpa_demo(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.A[6]=0xFFC800;
  MEM[0xFFC824]=0x00; MEM[0xFFC825]=0x10; cpu.A[5]=0x10;
  MEM[0xFFC7C6]=0x00; MEM[0xFFC7C7]=0x00; MEM[0xFFC7C8]=0x00; MEM[0xFFC7C9]=0x50;
  cpu.A[4]=0x4F;
  cmpa_demo();
  assert(cpu.SR&0x0008);
  assert(cpu.SR&0x0001);
  assert(!(cpu.SR&0x0004));
  // cmp.w disp + cmpi.w disp + cmpi.l abs: all equal -> Z
  extern void cmpx_demo(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFC800; cpu.D[1]=5;
  MEM[0xFFC804]=0x00; MEM[0xFFC805]=0x05;
  MEM[0xFFC820]=0x03; MEM[0xFFC821]=0x00;
  MEM[0xFFC3F6]=0xFF; MEM[0xFFC3F7]=0xFF; MEM[0xFFC3F8]=0xC4; MEM[0xFFC3F9]=0x06;
  cmpx_demo();
  assert(cpu.SR&0x0004);
  assert(!(cpu.SR&0x0001));
  assert(!(cpu.SR&0x0008));
  // nonzero tail: cmpi.l mem one higher -> N=1 C=1
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFC800; cpu.D[1]=5;
  MEM[0xFFC804]=0x00; MEM[0xFFC805]=0x05;
  MEM[0xFFC820]=0x03; MEM[0xFFC821]=0x00;
  MEM[0xFFC3F6]=0xFF; MEM[0xFFC3F7]=0xFF; MEM[0xFFC3F8]=0xC4; MEM[0xFFC3F9]=0x05;
  cmpx_demo();
  assert(cpu.SR&0x0008);
  assert(cpu.SR&0x0001);
  assert(!(cpu.SR&0x0004));
  // andi.w sr: mask interrupt bits
  extern void sr2_demo(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2700;
  sr2_demo();
  assert(cpu.SR==0x2000);
  printf("addr PASS\n"); return 0;
}
