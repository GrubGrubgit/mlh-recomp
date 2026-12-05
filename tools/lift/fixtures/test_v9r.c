#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v9r.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void mwpi_demo(void); extern void shm_demo(void); extern void mlpi_demo(void);
  extern void eorcmp_demo(void); extern void sbbadd_demo(void); extern void subadd_demo(void);
  extern void addsub_demo(void); extern void addw_demo(void); extern void ornot_demo(void);
  extern void andi_demo(void); extern void andstk_demo(void); extern void tst_demo(void);
  extern void mbmm_demo(void); extern void stack_demo(void); extern void stk2_demo(void);
  extern void mbidx_demo(void); extern void mbidx2_demo(void); extern void mwidx_demo(void);
  extern void mlidx_demo(void); extern void mlidx2_demo(void); extern void addamovep_demo(void);
  extern void rot_demo(void); extern void oradd_demo(void);
  // move.w Dn,(An)+ x2 (flags last-wins: 0xFF80 N=1)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x1234; cpu.A[0]=0xFFE200; cpu.D[1]=0xFF80; cpu.A[5]=0xFFE300;
  mwpi_demo();
  assert(RD16(0xFFE200)==0x1234);
  assert(cpu.A[0]==0xFFE202);
  assert(RD16(0xFFE300)==0xFF80);
  assert(cpu.A[5]==0xFFE302);
  assert(cpu.SR==0x0008);
  // lsl.w (An) (0x8000 -> 0, X/C set) + asr.w disp (0x0002 -> 0x0001, clears X/C)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[6]=0xFFE400; MEM[0xFFE400]=0x80; MEM[0xFFE401]=0x00;
  cpu.A[5]=0xFFE500; MEM[0xFFE504]=0x00; MEM[0xFFE505]=0x02;
  shm_demo();
  assert(RD16(0xFFE400)==0x0000);
  assert(RD16(0xFFE504)==0x0001);
  assert(cpu.SR==0x0000);
  // move.l (An)+,(An) + move.w (An)+,-(An) (flags last-wins: 0xABCD N=1)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFE600;
  MEM[0xFFE600]=0x11; MEM[0xFFE601]=0x22; MEM[0xFFE602]=0x33; MEM[0xFFE603]=0x44;
  cpu.A[2]=0xFFE700; cpu.A[3]=0xFFE800; MEM[0xFFE800]=0xAB; MEM[0xFFE801]=0xCD;
  cpu.A[7]=0xFFFFFF00;
  mlpi_demo();
  assert(cpu.A[1]==0xFFE604);
  assert(RD32(0xFFE700)==0x11223344);
  assert(cpu.A[3]==0xFFE802);
  assert(cpu.A[7]==0xFFFFFEFE);
  assert(RD16(0xFFFFFEFE)==0xABCD);
  assert(cpu.SR==0x0008);
  // eor.w Dn,(An)+ (0xF0F0^0x00FF) + cmp.b (An)+,Dn (equal -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=0x00FF; cpu.A[0]=0xFFD000; MEM[0xFFD000]=0xF0; MEM[0xFFD001]=0xF0;
  cpu.A[1]=0xFFD100; MEM[0xFFD100]=0x12; cpu.D[3]=0x12;
  eorcmp_demo();
  assert(RD16(0xFFD000)==0xF00F);
  assert(cpu.A[0]==0xFFD002);
  assert(cpu.A[1]==0xFFD101);
  assert(cpu.D[3]==0x12);
  assert(cpu.SR==0x0014);
  // sub.b Dn,(An)+ (0x10-0x04) + add.b Dn,(An)+ (0xF0+0x20, X/C set)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x04; cpu.A[1]=0xFFD000; MEM[0xFFD000]=0x10;
  cpu.D[1]=0x20; cpu.A[2]=0xFFD100; MEM[0xFFD100]=0xF0;
  sbbadd_demo();
  assert(MEM[0xFFD000]==0x0C);
  assert(cpu.A[1]==0xFFD001);
  assert(MEM[0xFFD100]==0x10);
  assert(cpu.A[2]==0xFFD101);
  assert((cpu.SR&0x001F)==0x0011);
  // sub.b imm,Dn (0x45-0x40) + add.l (An),Dn (3+7)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=0x45; cpu.A[6]=0xFFD100;
  MEM[0xFFD100]=0x00; MEM[0xFFD101]=0x00; MEM[0xFFD102]=0x00; MEM[0xFFD103]=0x07;
  cpu.D[0]=0x03;
  subadd_demo();
  assert(cpu.D[2]==0x05);
  assert(cpu.D[0]==10);
  assert((cpu.SR&0x001F)==0);
  // add.l imm,Dn + sub.l imm,Dn (5-0x10001 -> 0xFFFF0004, N/X/C set)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=0x00020000; cpu.D[0]=0x05;
  addsub_demo();
  assert(cpu.D[2]==0x00030000);
  assert(cpu.D[0]==0xFFFF0004);
  assert((cpu.SR&0x001F)==0x0019);
  // add.w An,Dn (1+0x1234) + add.w (An),Dn (5+2)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0x1234; cpu.D[2]=0x01; cpu.A[5]=0xFFD200;
  MEM[0xFFD200]=0x00; MEM[0xFFD201]=0x02; cpu.D[3]=0x05;
  addw_demo();
  assert(cpu.D[2]==0x1235);
  assert(cpu.D[3]==0x0007);
  assert((cpu.SR&0x001F)==0);
  // or.l abs.w,Dn + not.b/not.l/not.b-abs (flags last-wins: ~0x7F=0x80 N=1)
  memset(&cpu,0,sizeof(cpu));
  MEM[0xFFEB2A]=0x00; MEM[0xFFEB2B]=0xFF; MEM[0xFFEB2C]=0x00; MEM[0xFFEB2D]=0xFF;
  cpu.D[0]=0x0F0F0F0F; cpu.D[1]=0x123400; cpu.D[2]=0; MEM[0xFFFF00]=0x7F;
  ornot_demo();
  assert(cpu.D[0]==0x0FFF0FFF);
  assert(cpu.D[1]==0x1234FF);
  assert(cpu.D[2]==0xFFFFFFFF);
  assert(MEM[0xFFFF00]==0x80);
  assert(cpu.SR==0x0008);
  // andi.b Dn x2 + andi.w disp (flags last-wins: X preserved, 0x0003)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010; cpu.D[0]=0xFF; cpu.D[1]=0xFF;
  cpu.A[6]=0xFFD000; MEM[0xFFCFFA]=0xFF; MEM[0xFFCFFB]=0xFF;
  andi_demo();
  assert((cpu.D[0]&0xFF)==0xC0);
  assert((cpu.D[1]&0xFF)==0x3F);
  assert(RD16(0xFFCFFA)==0x0003);
  assert(cpu.SR==0x0010);
  // and.w idx,Dn (5&0x20=0 -> Z) + move.w (An),disp-a7 (clears Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFE900; cpu.D[0]=6; MEM[0xFFE906]=0x00; MEM[0xFFE907]=0x20;
  cpu.D[1]=0x05; cpu.A[2]=0xFFEA00; MEM[0xFFEA00]=0x00; MEM[0xFFEA01]=0x07;
  cpu.A[7]=0xFFFFFF00;
  andstk_demo();
  assert(cpu.D[1]==0);
  assert(RD16(0xFFFFFF14)==0x0007);
  assert(cpu.SR==0);
  // tst.b abs.l + tst.b (An)+ (flags last-wins: 0x80 N=1)
  memset(&cpu,0,sizeof(cpu));
  MEM[0x200500]=0x00; cpu.A[0]=0xFFEB00; MEM[0xFFEB00]=0x80;
  tst_demo();
  assert(cpu.A[0]==0xFFEB01);
  assert(cpu.SR==0x0008);
  // move.b mem-mem x3 (flags last-wins: 0x80 N=1)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFD300; MEM[0xFFD300]=0x42; MEM[0xFFD301]=0x17; cpu.A[0]=0xFFD400;
  cpu.A[1]=0xFFD500; cpu.A[2]=0xFFD600; MEM[0xFFD600]=0x80; cpu.A[3]=0xFFD700;
  mbmm_demo();
  assert(MEM[0xFFD400]==0x42);
  assert(MEM[0xFFD500]==0x17);
  assert(MEM[0xFFD701]==0x80);
  assert(cpu.SR==0x0008);
  // move.l disp,-(An) + move.l (An)+,disp round-trip via a7
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFE000;
  MEM[0xFFE010]=0xDE; MEM[0xFFE011]=0xAD; MEM[0xFFE012]=0xBE; MEM[0xFFE013]=0xEF;
  cpu.A[7]=0xFFFFFF00;
  stack_demo();
  assert(cpu.A[7]==0xFFFFFF00);
  assert(RD32(0xFFFFFEFC)==0xDEADBEEF);
  assert(RD32(0xFFE010)==0xDEADBEEF);
  assert(cpu.SR==0x0008);
  // move.l (An)+,disp-a7 + move.l imm,(An)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFEC00;
  MEM[0xFFEC00]=0x01; MEM[0xFFEC01]=0x02; MEM[0xFFEC02]=0x03; MEM[0xFFEC03]=0x04;
  cpu.A[7]=0xFFFFFF00; cpu.A[1]=0xFFED00;
  stk2_demo();
  assert(cpu.A[0]==0xFFEC04);
  assert(RD32(0xFFFFFF24)==0x01020304);
  assert(RD32(0xFFED00)==0x00001234);
  assert(cpu.SR==0);
  // move.b idx,disp + idx,disp + (An),disp-idx (flags last-wins: 0x77)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFD000; cpu.D[1]=3; MEM[0xFFD003]=0x55;
  cpu.A[0]=0xFFD100; cpu.A[3]=0xFFD200; cpu.D[0]=4; MEM[0xFFD204]=0xAA;
  cpu.A[2]=0xFFD300; cpu.A[4]=0xFFD900; MEM[0xFFD900]=0x77;
  cpu.A[5]=0xFFDA00; cpu.D[3]=8;
  mbidx_demo();
  assert(MEM[0xFFD101]==0x55);
  assert(MEM[0xFFD302]==0xAA);
  assert(MEM[0xFFDA0A]==0x77);
  assert(cpu.SR==0);
  // move.b disp-idx,bare-idx + idx,idx + imm,idx (flags last-wins: 0 -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD400; cpu.D[0]=5; MEM[0xFFD419]=0x11;
  cpu.A[5]=0xFFD500;
  cpu.A[2]=0xFFD600; MEM[0xFFD608]=0x22; cpu.D[4]=7;
  cpu.A[1]=0xFFD700; cpu.D[2]=9;
  mbidx2_demo();
  assert(MEM[0xFFD505]==0x11);
  assert(MEM[0xFFD60A]==0x22);
  assert(MEM[0xFFD709]==0x00);
  assert(cpu.SR==0x0004);
  // move.w Dn,idx + idx,idx (flags last-wins: 0x1234)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[0]=0xFFD800; cpu.D[0]=0xBE; cpu.D[4]=6;
  cpu.A[1]=0xFFD900; cpu.D[1]=3; MEM[0xFFD905]=0x12; MEM[0xFFD906]=0x34;
  mwidx_demo();
  assert(RD16(0xFFD80C)==0x00BE);
  assert(RD16(0xFFD908)==0x1234);
  assert(cpu.SR==0);
  // move.l idx,(An) + move.l An,idx (flags last-wins: 0x00FFE500 N=Z=0)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFDA00; cpu.D[1]=4;
  MEM[0xFFDA0A]=0xDE; MEM[0xFFDA0B]=0xAD; MEM[0xFFDA0C]=0xBE; MEM[0xFFDA0D]=0xEF;
  cpu.A[0]=0x00FFE500; cpu.A[6]=0xFFDC00;
  mlidx_demo();
  assert(RD32(0x00FFE500)==0xDEADBEEF);
  assert(RD32(0xFFDC18)==0x00FFE500);
  assert(cpu.SR==0);
  // move.l (An),idx + move.w idx,abs.l (flags last-wins: 0x55AA)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFDD00;
  MEM[0xFFDD00]=0x00; MEM[0xFFDD01]=0x00; MEM[0xFFDD02]=0x00; MEM[0xFFDD03]=0x10;
  cpu.A[6]=0xFFDE00; cpu.D[1]=4; cpu.A[0]=0xFFDF00; cpu.D[0]=8;
  MEM[0xFFDF08]=0x55; MEM[0xFFDF09]=0xAA;
  mlidx2_demo();
  assert(RD32(0xFFDE38)==0x00000010);
  assert(RD16(0xC00004)==0x55AA);
  assert(cpu.SR==0);
  // adda.w idx,An (A0 0x100000-16) + movep.l (no flags from adda; N from movep)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[1]=0xFFE000; cpu.D[0]=6; MEM[0xFFE00A]=0xFF; MEM[0xFFE00B]=0xF0;
  cpu.A[0]=0x00100000; cpu.D[1]=0xA1B2C3D4; cpu.A[3]=0xFFE100;
  addamovep_demo();
  assert(cpu.A[0]==0x000FFFF0);
  assert(MEM[0xFFE102]==0xA1);
  assert(MEM[0xFFE104]==0xB2);
  assert(MEM[0xFFE106]==0xC3);
  assert(MEM[0xFFE108]==0xD4);
  assert(cpu.SR==0x0008);
  // ror/rol/rot-imm chain (flags last-wins: asl.b #2 on 0x40 -> 0, X/C/Z set)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[1]=0x80000001; cpu.D[3]=0x00000001; cpu.D[0]=0x00000001;
  cpu.D[4]=0x40000000; cpu.D[5]=0x40;
  rot_demo();
  assert(cpu.D[1]==0xC0000000);
  assert(cpu.D[3]==0x00000000);
  assert(cpu.D[0]==0x00008000);
  assert(cpu.D[4]==0x80000001);
  assert((cpu.D[5]&0xFF)==0x00);
  assert(cpu.SR==0x0015);
  // or.l disp,Dn + add.w Dn,abs.w + adda.w postinc + cmp.b abs.w (Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0xFFD000;
  MEM[0xFFD008]=0x00; MEM[0xFFD009]=0x00; MEM[0xFFD00A]=0x00; MEM[0xFFD00B]=0x0F;
  cpu.D[0]=0xF0; MEM[0xFFFF00]=0x01; MEM[0xFFFF01]=0x00;
  cpu.A[1]=0xFFD100; MEM[0xFFD100]=0xFF; MEM[0xFFD101]=0xF0;
  cpu.A[2]=0x00100000; MEM[0xFFFE00]=0x05; cpu.D[2]=0x05;
  oradd_demo();
  assert(cpu.D[0]==0xFF);
  assert(RD16(0xFFFF00)==0x01FF);
  assert(cpu.A[1]==0xFFD102);
  assert(cpu.A[2]==0x000FFFF0);
  assert(cpu.SR==0x0004);
  printf("v9r PASS\n");
  return 0;
}
