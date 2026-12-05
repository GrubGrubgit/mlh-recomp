#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "t9q.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void t9q_moveb(void); extern void t9q_movel(void); extern void t9q_neg(void);
  extern void t9q_mulcmp(void); extern void t9q_cmpadd(void); extern void t9q_roxsub(void);
  extern void t9q_movea(void); extern void t9q_memmv(void); extern void t9q_absl(void);
  extern void t9q_scc(void);
  // move.b abs.l,Dn: 0x85 -> N=1, X preserved
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xAB0000; cpu.SR=0x0010; MEM[0x200400]=0x85;
  t9q_moveb();
  assert(cpu.D[0]==0xAB0085);
  assert(cpu.SR&0x0010);
  assert(cpu.SR&0x0008);
  assert(!(cpu.SR&0x0007));
  // move.l abs.w,disp + move.l imm,abs.w (flags last-wins: 0x12345678 N=Z=0)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010; cpu.A[1]=0xFFD000;
  MEM[0xFFFF00]=0x01; MEM[0xFFFF01]=0x02; MEM[0xFFFF02]=0x03; MEM[0xFFFF03]=0x04;
  t9q_movel();
  assert(RD32(0xFFD010)==0x01020304);
  assert(RD32(0xFFFF10)==0x12345678);
  assert(cpu.SR==0x0010);
  // neg.b Dn + neg.w disp (flags last-wins: 0-3 -> 0xFFFD, N/X/C set, V=0)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0x05; cpu.A[2]=0xFFD100; MEM[0xFFD0F8]=0x00; MEM[0xFFD0F9]=0x03;
  t9q_neg();
  assert((cpu.D[0]&0xFF)==0xFB);
  assert(RD16(0xFFD0F8)==0xFFFD);
  assert((cpu.SR&0x001F)==0x0019);
  // mulu.w abs.w,Dn + cmpi.l imm,Dn (flags last-wins: equal -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[2]=3; MEM[0x400]=0x00; MEM[0x401]=0x10; cpu.D[3]=0x11223344;
  t9q_mulcmp();
  assert(cpu.D[2]==0x30);
  assert(cpu.SR&0x0004);
  assert(!(cpu.SR&0x000B));
  // cmpi.w imm,abs.l + add.l (An)+,Dn (flags last-wins: 5+2=7, all clear)
  memset(&cpu,0,sizeof(cpu));
  MEM[0x200500]=0x12; MEM[0x200501]=0x34;
  cpu.A[0]=0xFFD200;
  MEM[0xFFD200]=0x00; MEM[0xFFD201]=0x00; MEM[0xFFD202]=0x00; MEM[0xFFD203]=0x02;
  cpu.D[4]=5;
  t9q_cmpadd();
  assert(cpu.D[4]==7);
  assert(cpu.A[0]==0xFFD204);
  assert((cpu.SR&0x001F)==0);
  // roxl.w imm,Dn (0x8001 -> 0x0002, X/C set) + sub.l An,Dn (0x20-0x10, clears X/C)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[5]=0xDEAD8001; cpu.SR=0x0000; cpu.A[6]=0x10; cpu.D[6]=0x20;
  t9q_roxsub();
  assert((cpu.D[5]&0xFFFF)==0x0002);
  assert(cpu.D[6]==0x10);
  assert((cpu.SR&0x001F)==0);
  // movea.w Dn,An (sign-extend 0xFFF0) + movea.w (An),An (0x0010); SR untouched
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x2700; cpu.D[0]=0x1234FFF0; cpu.A[2]=0xFFD300;
  MEM[0xFFD300]=0x00; MEM[0xFFD301]=0x10;
  t9q_movea();
  assert(cpu.A[1]==0xFFFFFFF0);
  assert(cpu.A[3]==0x00000010);
  assert(cpu.SR==0x2700);
  // move.w (An)+,disp + move.l (An),disp (flags last-wins: 0x01020304 N=Z=0)
  memset(&cpu,0,sizeof(cpu));
  cpu.SR=0x0010; cpu.A[0]=0xFFD400; MEM[0xFFD400]=0xAB; MEM[0xFFD401]=0xCD;
  cpu.A[1]=0xFFD500; cpu.A[2]=0xFFD600;
  MEM[0xFFD600]=0x01; MEM[0xFFD601]=0x02; MEM[0xFFD602]=0x03; MEM[0xFFD603]=0x04;
  cpu.A[3]=0xFFD700;
  t9q_memmv();
  assert(cpu.A[0]==0xFFD402);
  assert(RD16(0xFFD510)==0xABCD);
  assert(RD32(0xFFD6FC)==0x01020304);
  assert(cpu.SR==0x0010);
  // move.l abs.l,disp + move.w An,(An) (flags last-wins: 0x1234 N=Z=0; An source preserved)
  memset(&cpu,0,sizeof(cpu));
  MEM[0x200600]=0xFF; MEM[0x200601]=0xFE; MEM[0x200602]=0x00; MEM[0x200603]=0x01;
  cpu.A[4]=0xFFD800; cpu.A[5]=0x00001234; cpu.A[6]=0xFFD900;
  t9q_absl();
  assert(RD32(0xFFD814)==0xFFFE0001);
  assert(RD16(0xFFD900)==0x1234);
  assert(cpu.A[5]==0x00001234);
  assert((cpu.SR&0x000F)==0);
  // st/sf Dn (0xFF/0x00 consts, no flag change) + cmpi.l imm,Dn (equal -> Z)
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=0xAB1234; cpu.D[1]=0xCD5678; cpu.D[7]=0x11223344;
  t9q_scc();
  assert(cpu.D[0]==0xAB12FF);
  assert(cpu.D[1]==0xCD5600);
  assert(cpu.D[7]==0x11223344);
  assert(cpu.SR&0x0004);
  printf("t9q PASS\n");
  return 0;
}
