#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "mvt.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void mvl1_demo(void); extern void mvl2_demo(void); extern void mvl3_demo(void);
  extern void mvl4_demo(void); extern void mvw1_demo(void); extern void mvw2_demo(void);
  extern void mvw3_demo(void); extern void mvw4_demo(void); extern void mvw5_demo(void);
  extern void mvsr_demo(void); extern void mvb1_demo(void); extern void mvb2_demo(void);
  extern void mvb3_demo(void);
  // move.l Dn,Dm + An,(An): d1=d0, (a5)=a0
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x11223344; cpu.A[0]=0xFFC900; cpu.A[5]=0xFFC800;
  mvl1_demo();
  assert(cpu.D[1]==0x11223344);
  assert(!(cpu.SR&0x0004));
  assert(RD32(0xFFC800)==0xFFC900);
  // move.l Dn,(An) + An,disp: (a0)=d2, $c(a5)=a1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=0xAABBCCDD; cpu.A[0]=0xFFC810; cpu.A[1]=0x12345678; cpu.A[5]=0xFFC820;
  mvl2_demo();
  assert(RD32(0xFFC810)==0xAABBCCDD);
  assert(RD32(0xFFC82C)==0x12345678);
  // move.l Dn,(An)+ + (An)+,(An)+
  memset(&cpu,0,sizeof(cpu));
  cpu.D[3]=0x01020304; cpu.A[1]=0xFFC830; cpu.A[2]=0xFFC840; cpu.A[3]=0xFFC850;
  MEM[0xFFC840]=0xDE; MEM[0xFFC841]=0xAD; MEM[0xFFC842]=0xBE; MEM[0xFFC843]=0xEF;
  mvl3_demo();
  assert(RD32(0xFFC830)==0x01020304);
  assert(cpu.A[1]==0xFFC834);
  assert(RD32(0xFFC850)==0xDEADBEEF);
  assert(cpu.A[2]==0xFFC844); assert(cpu.A[3]==0xFFC854);
  // move.l (An),abs.w + An,disp-neg: abs=*(a4), -$4(a6)=a5
  memset(&cpu,0,sizeof(cpu));
  cpu.A[4]=0xFFC860; MEM[0xFFC860]=0x11; MEM[0xFFC861]=0x22; MEM[0xFFC862]=0x33; MEM[0xFFC863]=0x44;
  cpu.A[5]=0x55667788; cpu.A[6]=0xFFC870;
  mvl4_demo();
  assert(RD32(0xFFC612)==0x11223344);
  assert(RD32(0xFFC86C)==0x55667788);
  // move.w An,-(An) x2: push a5 then a0
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0x00001234; cpu.A[0]=0x0000ABCD; cpu.A[7]=0xFFFFFF00;
  mvw1_demo();
  assert(cpu.A[7]==0xFFFFFEFC);
  assert(RD16(0xFFFFFEFE)==0x1234);
  assert(RD16(0xFFFFFEFC)==0xABCD);
  // move.w An,disp + disp,-(An)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0x0000BEEF; cpu.A[4]=0xFFC800; cpu.A[1]=0xFFC900; cpu.A[7]=0xFFFFFF00;
  MEM[0xFFC904]=0xCA; MEM[0xFFC905]=0xFE;
  mvw2_demo();
  assert(RD16(0xFFCCA0)==0xBEEF);
  assert(cpu.A[7]==0xFFFFFEFE);
  assert(RD16(0xFFFFFEFE)==0xCAFE);
  // move.w (An),-(An) + abs.l,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFCA00; MEM[0xFFCA00]=0x12; MEM[0xFFCA01]=0x34; cpu.A[7]=0xFFFFFF00;
  MEM[0xC00004]=0x56; MEM[0xC00005]=0x78;
  mvw3_demo();
  assert(cpu.A[7]==0xFFFFFEFE);
  assert(RD16(0xFFFFFEFE)==0x1234);
  assert((cpu.D[0]&0xFFFF)==0x5678);
  // move.w abs.w,(An) + abs.w,disp: (a0)=*(-$359a.w), $10(a0)=*(-$187e.w)
  memset(&cpu,0,sizeof(cpu));
  MEM[0xFFCA66]=0x0F; MEM[0xFFCA67]=0x0F; cpu.A[0]=0xFFD000;
  MEM[0xFFE782]=0x33; MEM[0xFFE783]=0x33;
  mvw4_demo();
  assert(RD16(0xFFD000)==0x0F0F);
  assert(RD16(0xFFD010)==0x3333);
  // move.w disp,disp + Dn,(An)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[6]=0xFFD100; cpu.A[5]=0xFFD200; MEM[0xFFD104]=0x77; MEM[0xFFD105]=0x77;
  cpu.D[1]=0x1234;
  mvw5_demo();
  assert(RD16(0xFFD204)==0x7777);
  assert(RD16(0xFFD200)==0x1234);
  // move.w (An)+,sr
  memset(&cpu,0,sizeof(cpu));
  cpu.A[7]=0xFFFFFF00; MEM[0xFFFF00]=0x27; MEM[0xFFFF01]=0x00;
  mvsr_demo();
  assert(cpu.SR==0x2700);
  assert(cpu.A[7]==0xFFFFFF02);
  // move.b Dn,(An) + (An)+,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x00000042; cpu.A[5]=0xFFD300; cpu.A[3]=0xFFD310; MEM[0xFFD310]=0x99;
  mvb1_demo();
  assert(MEM[0xFFD300]==0x42);
  assert((cpu.D[0]&0xFF)==0x99);
  assert(cpu.A[3]==0xFFD311);
  // move.b Dn,(An)+ + (An)+,Dn
  memset(&cpu,0,sizeof(cpu));
  cpu.D[1]=0xAA; cpu.A[0]=0xFFD320; cpu.D[2]=0; MEM[0xFFD321]=0xBB;
  mvb2_demo();
  assert(MEM[0xFFD320]==0xAA);
  assert(cpu.A[0]==0xFFD322);
  assert((cpu.D[2]&0xFF)==0xBB);
  // move.b disp,disp
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD400; cpu.A[5]=0xFFD500; MEM[0xFFD46E]=0x5A;
  mvb3_demo();
  assert(MEM[0xFFD56E]==0x5A);
  printf("mvt PASS\n"); return 0;
}
