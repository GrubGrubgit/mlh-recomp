#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v9w.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void w_d1(void); extern void w_d2(void); extern void w_d3(void);
  extern void w_d4(void); extern void w_d5(void); extern void w_d6(void);
  extern void w_d7(void); extern void w_d8(void); extern void w_d9(void);
  // lsl.l x2 (last: 0x80000000<<1 -> 0, C=X=1, Z=1)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010; cpu.D[1]=3; cpu.D[0]=0x40000001; cpu.D[3]=1; cpu.D[2]=0x80000000;
  w_d1();
  assert(cpu.D[0]==0x00000008);
  assert(cpu.D[2]==0x00000000);
  assert(cpu.SR==0x0015);
  // lsl.w count 0 (result kept, C=0, X kept)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010; cpu.D[2]=0; cpu.D[1]=0xFFFF1234;
  w_d2();
  assert(cpu.D[1]==0xFFFF1234);
  assert(cpu.SR==0x0010);
  // lsr.w x2 (last: 0xABCD>>16 -> 0, C=X=1, Z=1)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=4; cpu.D[1]=0xFFFF1230; cpu.D[4]=16; cpu.D[3]=0x1234ABCD;
  w_d3();
  assert(cpu.D[1]==0xFFFF0123);
  assert(cpu.D[3]==0x12340000);
  assert(cpu.SR==0x0015);
  // asr.l x2 (last: 40>> -> 0, C=X=0, Z=1)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=1; cpu.D[0]=0x80000002; cpu.D[1]=40; cpu.D[3]=0x12345678;
  w_d4();
  assert(cpu.D[0]==0xC0000001);
  assert(cpu.D[3]==0x00000000);
  assert(cpu.SR==0x0004);
  // asl.l overflow (V=1, r=0) then asl.w count 0 (X kept)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[4]=2; cpu.D[5]=0x40000000; cpu.D[3]=0; cpu.D[1]=0xDEAD00C0;
  w_d5();
  assert(cpu.D[5]==0x00000000);
  assert(cpu.D[1]==0xDEAD00C0);
  assert(cpu.SR==0x0010);
  // ror.l x2 (last: count 0 via d3 -> kept, C=0)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=1; cpu.D[0]=0x00000001; cpu.D[3]=0; cpu.D[1]=0x12345678;
  w_d6();
  assert(cpu.D[0]==0x80000000);
  assert(cpu.D[1]==0x12345678);
  assert(cpu.SR==0x0000);
  // addx.l then subx.l with X chaining (D0=1-5-1=-5, N/X/C set)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0014; cpu.D[0]=1; cpu.D[4]=0xFFFFFFFF; cpu.D[3]=5;
  w_d7();
  assert(cpu.D[4]==0x00000001);
  assert(cpu.D[0]==0xFFFFFFFB);
  assert(cpu.SR==0x0019);
  // subx.b self with X (5-5-1=0xFF, N/X/C set)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0014; cpu.D[0]=0x123405;
  w_d8();
  assert(cpu.D[0]==0x1234FF);
  assert(cpu.SR==0x0019);
  // sbcd.b x2 (25-17-X(1)=07; 42-50 borrow -> 0x92, N/X/C)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0014; cpu.D[4]=0x17; cpu.D[0]=0xFF25; cpu.D[1]=0x50; cpu.D[5]=0xFF42;
  w_d9();
  assert((cpu.D[0]&0xFF)==0x07);
  assert(cpu.D[5]==0xFF92);
  assert(cpu.SR==0x0019);
  printf("v9w PASS\n");
  return 0;
}
