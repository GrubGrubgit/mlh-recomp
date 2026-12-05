#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "neg.c"
int main(void){
  MEM=calloc(1<<24,1);
  // neg.w: 1 -> 0xFFFF, X=C=1, N=1, Z=0, V=0
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=1;
  neg_demo();
  assert((cpu.D[0]&0xFFFF)==0xFFFF);
  assert((cpu.SR&0x0011)==0x0011);
  assert(cpu.SR&0x0008);
  assert(!(cpu.SR&0x0004));
  assert(!(cpu.SR&0x0002));
  // neg.w: 0 -> 0, Z=1, X=C=0, upper preserved
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x12340000;
  neg_demo();
  assert(cpu.D[0]==0x12340000);
  assert(cpu.SR&0x0004);
  assert(!(cpu.SR&0x0011));
  // neg.w: 0x8000 -> 0x8000, V=1, X=C=1, N=1
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x8000;
  neg_demo();
  assert((cpu.D[0]&0xFFFF)==0x8000);
  assert(cpu.SR&0x0002);
  assert((cpu.SR&0x0011)==0x0011);
  assert(cpu.SR&0x0008);
  assert(!(cpu.SR&0x0004));
  // ext.w: 0xFF -> 0xFFFF (upper preserved); ext.l: 0xFF80 -> 0xFFFFFF80
  extern void ext_demo(void);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x123400FF; cpu.D[1]=0x0000FF80;
  ext_demo();
  assert(cpu.D[0]==0x1234FFFF);
  assert(cpu.D[1]==0xFFFFFF80);
  assert(cpu.SR&0x0008);
  assert(!(cpu.SR&0x0004));
  // ext zero path: ext.w 0x00 -> 0x0000 Z=1; ext.l 0x0000 -> 0
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xABCD0000; cpu.D[1]=0x00000000;
  ext_demo();
  assert(cpu.D[0]==0xABCD0000);
  assert(cpu.D[1]==0x00000000);
  assert(cpu.SR&0x0004);
  assert(!(cpu.SR&0x0008));
  // swap: words exchange, flags untouched
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x12345678; cpu.SR=0xFFFF;
  swap_demo();
  assert(cpu.D[0]==0x56781234);
  assert(cpu.SR==0xFFFF);
  printf("neg PASS\n"); return 0;
}
