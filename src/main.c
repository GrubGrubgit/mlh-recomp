#include "cpu.h"
void exec_one(void);
extern int stop_flag;
extern char stop_msg[];
extern long trace_start;
extern uint32_t usp_val;
int main(int argc, char **argv) {
  if (argc < 2) { printf("usage: recomp rom [steps]\n"); return 2; }
  mem = calloc(1 << 24, 1);
  FILE *f = fopen(argv[1], "rb");
  if (!f) { printf("no rom\n"); return 2; }
  fread(mem, 1, 0x200000, f); fclose(f);
  long n = argc > 2 ? atol(argv[2]) : 1000;
  long dumpat = argc > 3 ? atol(argv[3]) : -1;
  trace_start = argc > 4 ? atol(argv[4]) : 0;
  cpu.a[7] = mread32(0); cpu.pc = mread32(4); cpu.sr = 0x2700;
  trace_fp = fopen("/data/data/com.termux/files/home/storage/AiAgent/mutant-league/scratch/itrace.txt", "w");
  long i;
  for (i = 0; i < n && !stop_flag; i++) { exec_one();
    if (i == dumpat) { int k; for (k = 0; k < 8; k++) printf("d%d=%08x ", k, cpu.d[k]); printf("\n");
      for (k = 0; k < 8; k++) printf("a%d=%08x ", k, cpu.a[k]); printf("\n"); printf("sr=%04x usp=%08x\n", cpu.sr, usp_val); printf("stk=%08x %08x\n", mread32(cpu.a[7]), mread32(cpu.a[7]+4)); } }
  if (trace_fp) fclose(trace_fp);
  printf("steps=%ld pc=%06x sp=%08x stop=%d %s\n", i, cpu.pc & 0xFFFFFF, cpu.a[7], stop_flag, stop_msg);
  return 0;
}
