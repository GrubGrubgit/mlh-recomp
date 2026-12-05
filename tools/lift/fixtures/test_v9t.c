#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v9t.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void t1_demo(void); extern void t2_demo(void); extern void t3_demo(void);
  extern void t4_demo(void); extern void t5_demo(void); extern void t6_demo(void);
  extern void t7_demo(void);
  // move.l pc-idx push x2 (last: 0x00000005, flags clear; stack holds both)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[7]=0xFFFFFF00; cpu.D[0]=0x10; cpu.D[1]=0x20;
  MEM[0x2010]=0x11; MEM[0x2011]=0x22; MEM[0x2012]=0x33; MEM[0x2013]=0x44;
  MEM[0x2030]=0x00; MEM[0x2031]=0x00; MEM[0x2032]=0x00; MEM[0x2033]=0x05;
  t1_demo();
  assert(cpu.A[7]==0xFFFFFEF8);
  assert(RD32(0xFFFFFEF8)==0x00000005);
  assert(RD32(0xFFFFFEFC)==0x11223344);
  assert(cpu.SR==0x0000);
  // move.w pc-idx loads (last: 0x8001 N=1; high words preserved)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=0x08; cpu.D[3]=0xFFFF0000; cpu.D[4]=0x0000000C; cpu.D[5]=0x12340000;
  MEM[0x2028]=0x12; MEM[0x2029]=0x34;
  MEM[0x204C]=0x80; MEM[0x204D]=0x01;
  t2_demo();
  assert(cpu.D[3]==0xFFFF1234);
  assert(cpu.D[5]==0x12348001);
  assert(cpu.SR==0x0008);
  // move.w pc-idx stores (last: 0x0042 to A5-8, flags clear)
  memset(&cpu,0,sizeof(cpu));
  cpu.A[5]=0x280000; cpu.D[2]=4;
  MEM[0x2034]=0xAB; MEM[0x2035]=0xCD;
  MEM[0x2038]=0x00; MEM[0x2039]=0x42;
  t3_demo();
  assert(RD16(0x280008)==0xABCD);
  assert(RD16(0x27FFF8)==0x0042);
  assert(cpu.SR==0x0000);
  // move.b pc-idx loads incl .l high-bits index (last: 0x80 N=1)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[4]=0x06; cpu.D[5]=0xFF00; cpu.D[7]=0x00010006; cpu.D[6]=0x123400;
  MEM[0x2046]=0x77;
  MEM[0x12056]=0x80;
  t4_demo();
  assert(cpu.D[5]==0xFF77);
  assert(cpu.D[6]==0x123480);
  assert(cpu.SR==0x0008);
  // movea.l pc-idx (0xC0000080, SR untouched)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2700; cpu.D[0]=0x10;
  MEM[0x2070]=0xC0; MEM[0x2071]=0x00; MEM[0x2072]=0x00; MEM[0x2073]=0x80;
  t5_demo();
  assert(cpu.A[1]==0xC0000080);
  assert(cpu.SR==0x2700);
  // lea.l pc-idx with negative .w index (0x2070-16=0x2060, SR untouched)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2700; cpu.D[1]=0xFFF0;
  t6_demo();
  assert(cpu.A[2]==0x2060);
  assert(cpu.SR==0x2700);
  // add.b pc-idx (0xF0+0xC0=0xB0, X/C/N set, V clear)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[3]=0x05; cpu.D[6]=0x1234C0;
  MEM[0x2085]=0xF0;
  t7_demo();
  assert(cpu.D[6]==0x1234B0);
  assert((cpu.SR&0x001F)==0x0019);
  printf("v9t PASS\n");
  return 0;
}
