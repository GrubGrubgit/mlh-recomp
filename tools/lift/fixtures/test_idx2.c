#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "idx2.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void idxmv_demo(void); extern void idxmv2_demo(void); extern void idxmv3_demo(void);
  extern void idxmv4_demo(void); extern void idxmv5_demo(void); extern void idxmv6_demo(void);
  extern void idxmv7_demo(void); extern void idxmv8_demo(void); extern void idxmv9_demo(void);
  extern void idxmv10_demo(void); extern void idxmm_demo(void);
  // move.l idx,-(An) + Dn,disp-idx (D0 stays 8: value 8 stored)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD000; cpu.D[0]=8;
  MEM[0xFFD008]=0x01; MEM[0xFFD009]=0x02; MEM[0xFFD00A]=0x03; MEM[0xFFD00B]=0x04;
  cpu.A[7]=0xFFFFFF00; cpu.A[5]=0xFFD100; cpu.D[1]=2;
  idxmv_demo();
  assert(cpu.A[7]==0xFFFFFEFC);
  assert(RD32(0xFFFFFEFC)==0x01020304);
  assert(RD32(0xFFD108)==8);
  // move.w idx,disp + Dn,idx (value chains D0 low)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[3]=0xFFD200; cpu.D[0]=6; MEM[0xFFD206]=0xAB; MEM[0xFFD207]=0xCD;
  cpu.A[0]=0xFFD300; cpu.A[2]=0xFFD400; cpu.D[4]=4;
  idxmv2_demo();
  assert(RD16(0xFFD314)==0xABCD);
  assert(RD16(0xFFD404)==0x0006);
  // move.b idx,disp-idx + Dn,disp-idx
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFD500; cpu.D[0]=5; MEM[0xFFD505]=0x42;
  cpu.A[4]=0xFFD600; cpu.D[1]=7;
  cpu.A[5]=0xFFD700;
  idxmv3_demo();
  assert(MEM[0xFFD66F]==0x42);
  assert(MEM[0xFFD708]==0x07);
  // move.w disp,disp-idx + disp-idx,disp
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFD800; MEM[0xFFD824]=0x11; MEM[0xFFD825]=0x22; cpu.D[0]=4;
  cpu.A[1]=0xFFD900; cpu.D[2]=6; MEM[0xFFD90A]=0x33; MEM[0xFFD90B]=0x44;
  idxmv4_demo();
  assert(RD16(0xFFD82E)==0x1122);
  assert(RD16(0xFFD80C)==0x3344);
  // move.l disp-idx,-(An) + cmpi.b imm,idx (0x20 -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFDA00; cpu.D[0]=0x10;
  MEM[0xFFDA14]=0xAA; MEM[0xFFDA15]=0xBB; MEM[0xFFDA16]=0xCC; MEM[0xFFDA17]=0xDD;
  cpu.A[7]=0xFFFFFF00; cpu.A[4]=0xFFDB00; cpu.D[1]=3; MEM[0xFFDB03]=0x20;
  idxmv5_demo();
  assert(cpu.A[7]==0xFFFFFEFC);
  assert(RD32(0xFFFFFEFC)==0xAABBCCDD);
  assert(cpu.SR&0x0004);
  // move.l idx,(An) + idx,(An)+ (second overwrites low word)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFDC00; cpu.D[0]=0x0C;
  MEM[0xFFDC0C]=0x12; MEM[0xFFDC0D]=0x34; MEM[0xFFDC0E]=0x56; MEM[0xFFDC0F]=0x78;
  cpu.A[2]=0xFFDD00; cpu.A[3]=0xFFDE00; MEM[0xFFDE0C]=0x55; MEM[0xFFDE0D]=0xAA;
  idxmv6_demo();
  assert(RD32(0xFFDD00)==0x55AA5678);
  assert(cpu.A[2]==0xFFDD02);
  // move.b idx,(An)+ + cmp.b idx (0x02 vs 0x10 -> N,C)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFDF00; cpu.D[3]=0x02; MEM[0xFFDF02]=0x99;
  cpu.A[0]=0xFFE000; cpu.D[5]=4; MEM[0xFFDF04]=0x10;
  idxmv7_demo();
  assert(MEM[0xFFE000]==0x99);
  assert(cpu.A[0]==0xFFE001);
  assert(cpu.SR&0x0008);
  assert(cpu.SR&0x0001);
  assert(!(cpu.SR&0x0004));
  // move.l idx,disp + (An),idx (masked 0xFFFF10)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFE100; cpu.D[0]=0x14;
  MEM[0xFFE114]=0xCA; MEM[0xFFE115]=0xFE; MEM[0xFFE116]=0xBA; MEM[0xFFE117]=0xBE;
  cpu.A[3]=0xFFE200; cpu.A[2]=0xFFE300;
  MEM[0xFFE300]=0x13; MEM[0xFFE301]=0x57; MEM[0xFFE302]=0x24; MEM[0xFFE303]=0x68;
  cpu.A[7]=0xFFFFFF00;
  idxmv8_demo();
  assert(RD32(0xFFE22C)==0xCAFEBABE);
  assert(RD32(0xFFFF14)==0x13572468);
  // move.b disp-idx,(An) + disp-idx,abs.w
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFE400; cpu.D[3]=5; MEM[0xFFE407]=0x5A; cpu.A[0]=0xFFE500;
  cpu.D[0]=6; MEM[0xFFE508]=0x78; MEM[0xFFE509]=0x9A;
  idxmv9_demo();
  assert(MEM[0xFFE500]==0x5A);
  assert(RD16(0xFFE780)==0x789A);
  // move.b Dn,idx + move.w Dn,idx (index D0 low = 0x41)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x41; cpu.A[0]=0xFFE600; cpu.D[1]=8; cpu.D[3]=0xBEEF;
  idxmv10_demo();
  assert(MEM[0xFFE608]==0x41);
  assert(RD16(0xFFE641)==0xBEEF);
  // movem.w idx (index-in-list: base hoisted, D0=0x1111 then D1,D2 from base+2,+4)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[4]=0xFFE700; cpu.D[0]=6; cpu.D[5]=6;
  MEM[0xFFE706]=0x11; MEM[0xFFE707]=0x11; MEM[0xFFE708]=0x22; MEM[0xFFE709]=0x22;
  MEM[0xFFE70A]=0x33; MEM[0xFFE70B]=0x33; MEM[0xFFE716]=0x44; MEM[0xFFE717]=0x44;
  MEM[0xFFE718]=0x55; MEM[0xFFE719]=0x55;
  idxmm_demo();
  assert((cpu.D[0]&0xFFFF)==0x1111);
  assert((cpu.D[1]&0xFFFF)==0x2222);
  assert((cpu.D[2]&0xFFFF)==0x3333);
  assert((cpu.D[3]&0xFFFF)==0x4444);
  assert((cpu.D[4]&0xFFFF)==0x5555);
  printf("idx2 PASS\n"); return 0;
}
