#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "alu2.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void maw_demo(void); extern void shb_demo(void); extern void shw_demo(void);
  extern void shw2_demo(void); extern void eorb_demo(void); extern void orb_demo(void);
  extern void orb2_demo(void); extern void eoriw_demo(void); extern void stb_demo(void);
  extern void subq_demo(void); extern void addq_demo(void); extern void cmpw_demo(void);
  extern void addw_demo(void); extern void orw_demo(void); extern void orw2_demo(void);
  // movea.w (An)+,An: sign-extend + postinc
  memset(&cpu,0,sizeof(cpu));
  cpu.A[7]=0xFFFFFF00; MEM[0xFFFF00]=0xFF; MEM[0xFFFF01]=0xF0; MEM[0xFFFF02]=0x00; MEM[0xFFFF03]=0x10;
  maw_demo();
  assert(cpu.A[5]==0xFFFFFFF0);
  assert(cpu.A[0]==0x00000010);
  assert(cpu.A[7]==0xFFFFFF04);
  // lsl.b + lsr.l
  memset(&cpu,0,sizeof(cpu));
  cpu.D[1]=0x21; cpu.D[0]=0x01000000;
  shb_demo();
  assert((cpu.D[1]&0xFF)==0x84);
  assert(cpu.D[0]==0x00010000);
  assert(!(cpu.SR&0x0011));
  // lsl.l + lsr.w (flags = last op: 3>>1=1, C=X=1)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x00123456; cpu.D[2]=0x0003;
  shw_demo();
  assert(cpu.D[0]==0x12345600);
  assert((cpu.D[2]&0xFFFF)==0x0001);
  assert((cpu.SR&0x0011)==0x0011);
  // lsl.w + not.w (NOT preserves X=1 from shift)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[3]=0x4001; cpu.D[0]=0x00FF;
  shw2_demo();
  assert((cpu.D[3]&0xFFFF)==0x0004);
  assert((cpu.D[0]&0xFFFF)==0xFF00);
  assert(cpu.SR&0x0008);
  assert(cpu.SR&0x0010);
  assert(!(cpu.SR&0x0004));
  // eor.b Dn,Dn x2 (X=N=MSB)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[4]=0xF0; cpu.D[3]=0xFF; cpu.D[0]=0x0F;
  eorb_demo();
  assert((cpu.D[3]&0xFF)==0x0F);
  assert((cpu.D[0]&0xFF)==0xFF);
  assert((cpu.SR&0x0018)==0x0018);
  // or.b Dn,Dn + disp,Dn (X preserved)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[4]=0x0F; cpu.D[0]=0xF0; cpu.A[4]=0xFFD000; MEM[0xFFD006]=0x01; cpu.D[1]=0x80;
  orb_demo();
  assert((cpu.D[0]&0xFF)==0xFF);
  assert((cpu.D[1]&0xFF)==0x81);
  assert(cpu.SR&0x0008);
  // or.b imm + eori.b imm (flags = eor: 0x7F, N=X=0)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[3]=0x01; cpu.D[0]=0xFF;
  orb2_demo();
  assert((cpu.D[3]&0xFF)==0x81);
  assert((cpu.D[0]&0xFF)==0x7F);
  assert(!(cpu.SR&0x0018));
  // eori.w imm,abs.w
  memset(&cpu,0,sizeof(cpu));
  MEM[0xFFC322]=0x12; MEM[0xFFC323]=0x34;
  eoriw_demo();
  assert(RD16(0xFFC322)==0x1235);
  assert(!(cpu.SR&0x001C));
  // st.b mem x2 (no flags change)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2700; cpu.A[5]=0xFFD000; MEM[0xFFC405]=0x00; MEM[0xFFD06F]=0x00;
  stb_demo();
  assert(MEM[0xFFC405]==0xFF);
  assert(MEM[0xFFD06F]==0xFF);
  assert(cpu.SR==0x2700);
  // subq.b Dn + disp
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=0x05; cpu.A[4]=0xFFD100; MEM[0xFFD4A0]=0x10;
  subq_demo();
  assert((cpu.D[2]&0xFF)==0x04);
  assert(MEM[0xFFD4A0]==0x0F);
  assert(!(cpu.SR&0x0011));
  // addq.b Dn: 0xFF+1=0x00, Z=C=X=1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xFF;
  addq_demo();
  assert((cpu.D[0]&0xFF)==0x00);
  assert(cpu.SR&0x0004);
  assert((cpu.SR&0x0011)==0x0011);
  // cmp.w (An)+,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD200; MEM[0xFFD200]=0x00; MEM[0xFFD201]=0x10; cpu.D[1]=0x0020;
  cmpw_demo();
  assert(cpu.A[0]==0xFFD202);
  assert(!(cpu.SR&0x0005));
  // add.w abs.w,Dn
  memset(&cpu,0,sizeof(cpu));
  MEM[0xFFC2D4]=0x00; MEM[0xFFC2D5]=0x10; cpu.D[0]=0x0020;
  addw_demo();
  assert((cpu.D[0]&0xFFFF)==0x0030);
  // or.w Dn,abs.w + (An)+,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xF0F0; MEM[0xFFB000]=0x0F; MEM[0xFFB001]=0x0F;
  cpu.A[0]=0xFFD300; MEM[0xFFD300]=0x00; MEM[0xFFD301]=0xFF; cpu.D[1]=0xFF00;
  orw_demo();
  assert(RD16(0xFFB000)==0xFFFF);
  assert((cpu.D[1]&0xFFFF)==0xFFFF);
  assert(cpu.A[0]==0xFFD302);
  assert(cpu.SR&0x0008);
  // or.w disp,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD400; MEM[0xFFD402]=0x00; MEM[0xFFD403]=0x0F; cpu.D[0]=0xF000;
  orw2_demo();
  assert((cpu.D[0]&0xFFFF)==0xF00F);
  printf("alu2 PASS\n"); return 0;
}
