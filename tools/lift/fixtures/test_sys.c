#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "sys.c"
int main(void){
  MEM=calloc(1<<24,1);
  // and.b: 0xFF & 0x0F = 0x0F, X preserved, V=C=0, N=Z=0
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xAB0000FF; cpu.SR=0x0013;
  and_demo();
  assert(cpu.D[0]==0xAB00000F);
  assert(cpu.SR&0x0010);
  assert(!(cpu.SR&0x0003));
  assert(!(cpu.SR&0x0004)); assert(!(cpu.SR&0x0008));
  // and.b zero path: 0xF0 & 0x0F = 0x00, Z=1, X preserved
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xF0; cpu.SR=0x0010;
  and_demo();
  assert((cpu.D[0]&0xFF)==0x00);
  assert(cpu.D[0]==0x00);
  assert(cpu.SR&0x0004);
  assert(cpu.SR&0x0010);
  // eori ccr: 0 ^ 4 = 4 (Z set); 4 ^ 4 = 0 (Z clear)
  extern void ccr_demo(void);
  memset(&cpu,0,sizeof(cpu)); cpu.SR=0x0000;
  ccr_demo();
  assert((cpu.SR&0xFFFF)==0x0004);
  memset(&cpu,0,sizeof(cpu)); cpu.SR=0x0004;
  ccr_demo();
  assert((cpu.SR&0xFFFF)==0x0000);
  // move sr pushes SR; ori sr sets mask bits
  extern void sr_demo(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2000; cpu.A[7]=0xFFFFFF00;
  sr_demo();
  assert(cpu.A[7]==0xFFFFFEFE);
  assert(RD16(0xFFFFFEFE)==0x2000);
  assert(cpu.SR==0x2700);
  printf("sys PASS\n"); return 0;
}
