#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "shift.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void aslw_demo(void); extern void asll_demo(void); extern void asrw_demo(void);
  // lsr.b #$4: 0xF0 -> 0x0F, bit3 out = 0, upper preserved
  memset(&cpu,0,sizeof(cpu));
  cpu.D[1]=0xAB0000F0;
  lsrb_demo();
  assert(cpu.D[1]==0xAB00000F);
  assert(!(cpu.SR&0x0011));
  assert(!(cpu.SR&0x0004));
  // lsr.b carry+zero: 0x0F -> 0x00, bit3 out = 1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[1]=0x0F;
  lsrb_demo();
  assert((cpu.D[1]&0xFF)==0x00);
  assert((cpu.SR&0x0011)==0x0011);
  assert(cpu.SR&0x0004);
  // asl.w #$3: 0x4000 -> 0x0000, V=1 (sign changed), Z=1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=0x4000;
  aslw_demo();
  assert((cpu.D[2]&0xFFFF)==0x0000);
  assert(cpu.SR&0x0002);
  assert(cpu.SR&0x0004);
  assert(!(cpu.SR&0x0011));
  // asl.w no-overflow: 0x0001 -> 0x0008, V=0
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=0x0001;
  aslw_demo();
  assert((cpu.D[2]&0xFFFF)==0x0008);
  assert(!(cpu.SR&0x0002));
  assert(!(cpu.SR&0x0004));
  assert(!(cpu.SR&0x0008));
  // asl.l #$8: 0x00123456 -> 0x12345600, V=0
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x00123456;
  asll_demo();
  assert(cpu.D[0]==0x12345600);
  assert(!(cpu.SR&0x0002));
  assert(!(cpu.SR&0x0008));
  // asl.l overflow: 0x00800000 -> 0x80000000, V=1 N=1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x00800000;
  asll_demo();
  assert(cpu.D[0]==0x80000000);
  assert(cpu.SR&0x0002);
  assert(cpu.SR&0x0008);
  // asr.w #$2: 0x8003 -> 0xE000, bit1 out = 1, N=1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=0x8003;
  asrw_demo();
  assert((cpu.D[2]&0xFFFF)==0xE000);
  assert((cpu.SR&0x0011)==0x0011);
  assert(cpu.SR&0x0008);
  // asr.w clean: 0x0004 -> 0x0001
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=0x0004;
  asrw_demo();
  assert((cpu.D[2]&0xFFFF)==0x0001);
  assert(!(cpu.SR&0x0011));
  assert(!(cpu.SR&0x0004));
  printf("shift PASS\n"); return 0;
}
