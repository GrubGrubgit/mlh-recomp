#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "idx.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void idxw_demo(void); extern void idxa_demo(void); extern void idxb_demo(void);
  extern void idxcmp_demo(void); extern void idxlea_demo(void); extern void idxclr_demo(void);
  extern void idxtst_demo(void); extern void idxalu_demo(void); extern void idxmul_demo(void);
  extern void idxmovl_demo(void); extern void idxadda_demo(void); extern void idxor_demo(void);
  extern void idxbit_demo(void); extern void idxbit2_demo(void);
  // move.w idx / disp-idx
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD000; cpu.D[0]=4; MEM[0xFFD004]=0x12; MEM[0xFFD005]=0x34;
  cpu.A[1]=0xFFD100; cpu.D[2]=4; MEM[0xFFD106]=0x56; MEM[0xFFD107]=0x78;
  idxw_demo();
  assert((cpu.D[0]&0xFFFF)==0x1234);
  assert((cpu.D[1]&0xFFFF)==0x5678);
  // movea.l idx / disp-idx
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD200; cpu.D[0]=8;
  MEM[0xFFD208]=0xDE; MEM[0xFFD209]=0xAD; MEM[0xFFD20A]=0xBE; MEM[0xFFD20B]=0xEF;
  cpu.A[6]=0xFFD300; cpu.D[1]=0x10;
  MEM[0xFFD324]=0x12; MEM[0xFFD325]=0x34; MEM[0xFFD326]=0x56; MEM[0xFFD327]=0x78;
  idxa_demo();
  assert(cpu.A[0]==0xDEADBEEF);
  assert(cpu.A[1]==0x12345678);
  // move.b idx / neg-disp-idx (index = D0 low after first op = 0x77)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFD400; cpu.D[4]=6; MEM[0xFFD406]=0x77; MEM[0xFFD456]=0x42;
  idxb_demo();
  assert((cpu.D[0]&0xFF)==0x77);
  assert((cpu.D[1]&0xFF)==0x42);
  // cmp.w idx (pos) / disp-idx (equal -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFD500; cpu.D[1]=2; MEM[0xFFD502]=0x00; MEM[0xFFD503]=0x10; cpu.D[0]=0x0020;
  cpu.A[5]=0xFFD600; MEM[0xFFD650]=0x00; MEM[0xFFD651]=0x05; cpu.D[3]=0x0005;
  idxcmp_demo();
  assert(cpu.SR&0x0004);
  // lea.l idx / disp-idx (address math, no deref)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[4]=0xFFD000; cpu.D[0]=0x10;
  idxlea_demo();
  assert(cpu.A[0]==0xFFD010);
  assert(cpu.A[1]==0xFFD016);
  // clr.b idx / disp-idx
  memset(&cpu,0,sizeof(cpu));
  cpu.A[4]=0xFFD700; cpu.D[0]=3; MEM[0xFFD703]=0xAA;
  cpu.A[5]=0xFFD800; MEM[0xFFD840]=0xBB;
  idxclr_demo();
  assert(MEM[0xFFD703]==0x00);
  assert(MEM[0xFFD840]==0x00);
  assert(cpu.SR&0x0004);
  // tst.l disp-idx (zero -> Z) / tst.b idx (0x80 -> N)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFD900; cpu.D[1]=4;
  MEM[0xFFD90A]=0x00; MEM[0xFFD90B]=0x00; MEM[0xFFD90C]=0x00; MEM[0xFFD90D]=0x00;
  cpu.A[0]=0xFFDA00; MEM[0xFFDA04]=0x80;
  idxtst_demo();
  assert(cpu.SR&0x0008);
  assert(!(cpu.SR&0x0004));
  // add.w idx / sub.w idx
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFDB00; cpu.D[2]=2; MEM[0xFFDB02]=0x00; MEM[0xFFDB03]=0x01; cpu.D[0]=0x000F;
  cpu.D[3]=4; MEM[0xFFDB04]=0x00; MEM[0xFFDB05]=0x02; cpu.D[1]=0x0010;
  idxalu_demo();
  assert((cpu.D[0]&0xFFFF)==0x0010);
  assert((cpu.D[1]&0xFFFF)==0x000E);
  // mulu.w idx: 0x20 * 0x10 = 0x200
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFDC00; cpu.D[1]=6; MEM[0xFFDC06]=0x00; MEM[0xFFDC07]=0x10; cpu.D[0]=0x0020;
  idxmul_demo();
  assert(cpu.D[0]==0x200);
  // move.l idx (same reg index+dest) / disp-idx
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFDD00; cpu.D[0]=8;
  MEM[0xFFDD08]=0x11; MEM[0xFFDD09]=0x22; MEM[0xFFDD0A]=0x33; MEM[0xFFDD0B]=0x44;
  cpu.A[5]=0xFFDE00; cpu.D[1]=2;
  MEM[0xFFDE08]=0x55; MEM[0xFFDE09]=0x66; MEM[0xFFDE0A]=0x77; MEM[0xFFDE0B]=0x88;
  idxmovl_demo();
  assert(cpu.D[0]==0x11223344);
  assert(cpu.D[2]==0x55667788);
  // adda.w idx / or.b idx
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFDF00; cpu.D[2]=4; MEM[0xFFDF04]=0x00; MEM[0xFFDF05]=0x10;
  cpu.A[1]=0xFFE000; cpu.D[1]=3; MEM[0xFFE003]=0x0F; cpu.D[0]=0xF0;
  idxadda_demo();
  assert(cpu.A[0]==0xFFDF10);
  assert((cpu.D[0]&0xFF)==0xFF);
  // or.w long-index: A0 + D1(32-bit); .w would use only low word+sign-extend
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0x100000; cpu.D[1]=0x00020004; MEM[0x120004]=0x00; MEM[0x120005]=0xFF; cpu.D[0]=0xFF00;
  idxor_demo();
  assert((cpu.D[0]&0xFFFF)==0xFFFF);
  assert(cpu.SR&0x0008);
  // btst disp-idx (0x80 set -> !Z) / bchg idx (0x00 -> 0x01, was clear -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFE200; cpu.D[2]=4; MEM[0xFFE205]=0x80; cpu.D[1]=6; MEM[0xFFE206]=0x00;
  idxbit_demo();
  assert(MEM[0xFFE206]==0x01);
  assert(cpu.SR&0x0004);
  // btst Dn disp-idx (bit2 of 0x04 set -> !Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFE300; cpu.D[0]=2; MEM[0xFFE303]=0x04; cpu.D[2]=2;
  idxbit2_demo();
  assert(!(cpu.SR&0x0004));
  printf("idx PASS\n"); return 0;
}
