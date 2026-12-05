#include "cpu.h"
#include <sys/statvfs.h>
void exec_one(void);
extern int stop_flag;
extern char stop_msg[];
extern long trace_start;
extern uint32_t usp_val;
extern long vdp_dump_at;
extern long vdp_frames;
extern long vdp_n_ctrl, vdp_n_datawr, vdp_n_datard, vdp_n_dma;
int main(int argc, char **argv) {
  if (argc < 2) { printf("usage: recomp rom [steps]\n"); return 2; }
  mem = calloc(1 << 24, 1);
  FILE *f = fopen(argv[1], "rb");
  if (!f) { printf("no rom\n"); return 2; }
  fread(mem, 1, 0x200000, f); fclose(f);
  long n = argc > 2 ? atol(argv[2]) : 1000;
  long dumpat = argc > 3 ? atol(argv[3]) : -1;
  long dumpat2 = argc > 5 ? atol(argv[5]) : -2;
  trace_start = argc > 4 ? atol(argv[4]) : 0;
  vdp_dump_at = argc > 6 ? atol(argv[6]) : -1;
  if (argc > 7) io_script_load(argv[7]);
  sound_init();
  cpu.a[7] = mread32(0); cpu.pc = mread32(4); cpu.sr = 0x2700;
  trace_fp = 0;
  if (trace_start > 0 && trace_start < n) {
    struct statvfs sv;
    unsigned long long freeb = 0;
    if (statvfs("/data/data/com.termux/files/home/storage/AiAgent/mutant-league/scratch", &sv) == 0)
      freeb = (unsigned long long)sv.f_bavail * sv.f_frsize;
    if (freeb < 7516192768ULL) { printf("trace refused: only %llu MB free, need 7168 (6GB floor + margin)\n", freeb >> 20); }
    else trace_fp = fopen("/data/data/com.termux/files/home/storage/AiAgent/mutant-league/scratch/itrace.txt", "w");
  }
  long i;
  for (i = 0; i < n && !stop_flag; i++) { exec_one();
    if (i > 8000000 && cpu.a[7] < 0xFF0000 && cpu.a[7] > 0x1000) { printf("drop i=%ld pc=%06x a7=%08x", i, cpu.pc & 0xFFFFFF, cpu.a[7]); puts(""); break; }
    if (i > 8000000 && (cpu.pc & 1)) { printf("odd-pc i=%ld pc=%06x a7=%08x sr=%04x", i, cpu.pc & 0xFFFFFF, cpu.a[7], cpu.sr); puts(""); break; }
    if (i == dumpat || i == dumpat2) { int k; printf("at i=%ld pc=%06x a7=%08x\n", i, cpu.pc & 0xFFFFFF, cpu.a[7]);
      for (k = 0; k < 8; k++) printf("d%d=%08x ", k, cpu.d[k]); printf("\n");
      for (k = 0; k < 8; k++) printf("a%d=%08x ", k, cpu.a[k]); printf("\n");
      printf("sr=%04x usp=%08x\n", cpu.sr, usp_val);
           { int q; for (q=-0x88;q<=0x88;q+=4) printf("sp%+x=%08x\n", q, mread32(cpu.a[7]+q)); } } }
  if (trace_fp) fclose(trace_fp);
  { extern unsigned char pc_hist[1<<20];
    FILE *hf = fopen("/data/data/com.termux/files/home/storage/AiAgent/mutant-league/scratch/pc-ours-play.txt", "w");
    if (hf) {
      long n=0; for (long q=0;q<(1<<20);q++) if (pc_hist[q]) n++;
      fprintf(hf, "# ours-playcomprun mash 1.2B steps, entries=%ld\n", n);
      for (long q=0;q<(1<<20);q++) if (pc_hist[q]) fprintf(hf, "%x\t1\n", q<<1);
      fclose(hf);
    }
  }
  vdp_dump_sites();
    printf("vdp frames=%ld ctrl=%ld datawr=%ld datard=%ld dma=%ld", vdp_frames, vdp_n_ctrl, vdp_n_datawr, vdp_n_datard, vdp_n_dma); putchar(10);
  printf("steps=%ld pc=%06x sp=%08x stop=%d %s\n", i, cpu.pc & 0xFFFFFF, cpu.a[7], stop_flag, stop_msg);
  return 0;
}
