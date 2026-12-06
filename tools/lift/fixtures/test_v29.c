#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <unistd.h>
#include "runtime.h"
cpu_t cpu; uint8_t *MEM;
#include "v29.c"
int main(void){
  MEM=calloc(1<<24,1);
  extern void wait29x(void); extern void wait29y(void);
  alarm(10);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=5;
  wait29x();
  assert(cpu.D[1]==7);
  memset(&cpu,0,sizeof(cpu));
  cpu.D[0]=5; cpu.D[1]=3;
  wait29y();
  assert(cpu.D[2]==9);
  puts("v29 PASS"); return 0;
}
