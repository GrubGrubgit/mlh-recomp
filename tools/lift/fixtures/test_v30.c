#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v30.c"
int main(void){ 
  MEM=calloc(1<<24,1);
  extern void leal_se_forms(void);
  memset(&cpu,0,sizeof(cpu));
  leal_se_forms();
  assert(cpu.D[0]==0xFFFFE164);
  assert(cpu.D[1]==0xFFFFB100);
  assert(cpu.D[2]==0xFFFFC2DC);
  assert(cpu.D[3]==0x1F0);
  puts("v30 PASS"); return 0;
}
