#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v9y.c"
static uint32_t RD32m(uint32_t a){ return ((uint32_t)MEM[a&0xFFFFFF]<<24)|((uint32_t)MEM[(a+1)&0xFFFFFF]<<16)|((uint32_t)MEM[(a+2)&0xFFFFFF]<<8)|MEM[(a+3)&0xFFFFFF]; }
int main(void){
  MEM=calloc(1<<24,1);
  extern void y_alu(void); extern void y_abs(void); extern void y_move(void); extern void y_trap(void);
  // ALU shapes
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=1; cpu.D[1]=20; cpu.D[2]=0; cpu.D[3]=0x100; cpu.D[5]=0x120;
  cpu.A[1]=0x1000; cpu.A[3]=0x200; cpu.A[4]=0x6000; cpu.A[5]=0x8000; cpu.A[6]=0x5000;
  MEM[0x4FFE]=0x00; MEM[0x4FFF]=0x04;
  MEM[0xFFE6AA]=0x00; MEM[0xFFE6AB]=0x01; MEM[0xFFE6AC]=0x00; MEM[0xFFE6AD]=0x00;
  MEM[0x6000]=0x00; MEM[0x6001]=0x00; MEM[0x6002]=0x00; MEM[0x6003]=0x03;
  MEM[0x8000]=0x00; MEM[0x8001]=0x01; MEM[0x8002]=0x00; MEM[0x8003]=0x01;
  y_alu();
  assert(cpu.D[3]==0x120);
  assert(cpu.D[5]==0x104);
  assert(cpu.D[2]==0xC00);
  assert(cpu.D[1]==5);
  assert(cpu.D[0]==0x10001);
  assert(cpu.A[1]==0x1200);
  assert(cpu.SR==0x0004);
  // abs.l shapes
  memset(&cpu,0,sizeof(cpu));
  MEM[0x300000]=0x00; MEM[0x300001]=0x00;
  MEM[0x300002]=0x00; MEM[0x300003]=0x05;
  MEM[0x300004]=0x12; MEM[0x300005]=0x34;
  MEM[0x300006]=0x00;
  y_abs();
  assert(MEM[0x300000]==0xFF && MEM[0x300001]==0xFF);
  assert(MEM[0x300002]==0x00 && MEM[0x300003]==0x06);
  assert(MEM[0x300004]==0x00 && MEM[0x300005]==0x00);
  assert(MEM[0x300006]==0xFF);
  assert(cpu.SR==0x0004);
  // move shapes
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010;
  cpu.A[1]=0x7100; cpu.A[2]=0x300400; cpu.A[3]=0x300500; cpu.A[6]=0x300100;
  cpu.D[4]=8; cpu.D[6]=8;
  MEM[0x7100]=0x12; MEM[0x7102]=0x34; MEM[0x7104]=0x56; MEM[0x7106]=0x78;
  MEM[0x7110]=0x55; MEM[0x7111]=0x66; MEM[0x7112]=0x77; MEM[0x7113]=0x88;
  MEM[0x300300]=0x11; MEM[0x300301]=0x22; MEM[0x300302]=0x33; MEM[0x300303]=0x44;
  MEM[0x3004FF]=0xAB;
  MEM[0x70FF]=0x00;
  y_move();
  assert(cpu.D[1]==0x12345678);
  assert(RD32m(0x300108)==0x11223344);
  assert(RD32m(0x300508)==0x7100);
  assert(cpu.D[3]==0x11223344);
  assert(RD32m(0x300400)==0x55667788);
  assert(cpu.A[2]==0x300405);
  assert(MEM[0x300404]==0x66);
  assert((cpu.D[7]&0xFF)==0xAB);
  assert(cpu.A[3]==0x3004FF);
  assert(cpu.A[1]==0x70FF);
  assert(cpu.SR==0x0014);
  // illegal traps loudly in a child
  { pid_t p=fork(); assert(p>=0);
    if(p==0){ y_trap(); _exit(0); }
    int st=0; assert(waitpid(p,&st,0)==p);
    assert(WIFSIGNALED(st) && WTERMSIG(st)==SIGABRT); }
  printf("v9y PASS\n");
  return 0;
}
