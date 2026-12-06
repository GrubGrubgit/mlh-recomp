#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v25.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void rte_leaf(void); extern void rtr_leaf(void); extern void trapv_leaf(void);
  memset(&cpu,0,sizeof(cpu));
  rte_leaf();
  assert(cpu.D[0]==5);
  memset(&cpu,0,sizeof(cpu));
  rtr_leaf();
  assert(cpu.D[1]==7);
  memset(&cpu,0,sizeof(cpu));
  trapv_leaf();
  assert(cpu.D[2]==9 && cpu.D[3]==3);
  puts("v25 PASS"); return 0;
}
