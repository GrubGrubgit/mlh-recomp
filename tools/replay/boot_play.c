#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <signal.h>
#include "runtime.h"
cpu_t cpu;
uint8_t *MEM;
#include "../../gen/mega.c"
/* Replay v1 boot driver: pads from a replay file, per-frame hashes. */
#define MAXCH 4096
static int ch_frame[MAXCH];
static uint8_t ch_t0[MAXCH][2], ch_t1[MAXCH][2];
static int nch = 0;
static int ch_idx = 0;
static uint8_t cur_t0[2] = {0,0}, cur_t1[2] = {0,0};
static int add_btn(char *name, uint8_t *t0, uint8_t *t1){
  if(!strcmp(name,"up")){*t0|=0x01;*t1|=0x01;return 0;}
  if(!strcmp(name,"down")){*t0|=0x02;*t1|=0x02;return 0;}
  if(!strcmp(name,"left")){*t1|=0x04;return 0;}
  if(!strcmp(name,"right")){*t1|=0x08;return 0;}
  if(!strcmp(name,"a")){*t0|=0x10;return 0;}
  if(!strcmp(name,"b")){*t1|=0x10;return 0;}
  if(!strcmp(name,"c")){*t1|=0x20;return 0;}
  if(!strcmp(name,"start")){*t0|=0x20;return 0;}
  return -1;
}
static int parse_spec(char *s, uint8_t *t0, uint8_t *t1){
  *t0=0;*t1=0;
  if(!strcmp(s,"-")) return 0;
  char *tok = strtok(s, ",");
  while(tok){
    while(*tok==' '||*tok=='	') tok++;
    char *e = tok + strlen(tok);
    while(e>tok && (e[-1]==' '||e[-1]=='	'||e[-1]==10||e[-1]==13)) e--;
    *e=0;
    if(add_btn(tok,t0,t1)) return -1;
    tok = strtok(0, ",");
  }
  return 0;
}
static int load_replay(const char *path){
  FILE *f = fopen(path, "r");
  if(!f) return -1;
  char line[512];
  int ln = 0, have_v = 0, have_g = 0, have_s = 0, lastf = -1;
  while(fgets(line, sizeof(line), f)){
    ln++;
    char *c = strchr(line, '#');
    if(c) *c = 0;
    char a[64], b[64], d[64], e[64];
    int n;
    if(sscanf(line, " v %63s", a) == 1){ if(strcmp(a,"1")) return -2; have_v = 1; continue; }
    if(sscanf(line, " game %63s", a) == 1){ have_g = 1; continue; }
    if(sscanf(line, " start %63s", a) == 1){
      if(strcmp(a,"power-on")) return -2; have_s = 1; continue;
    }
    if(sscanf(line, " f %d p1 %63s p2 %63s", &n, b, d) == 3){
      uint8_t t0, t1, u0, u1;
      char b2[64], d2[64];
      strcpy(b2, b); strcpy(d2, d);
      if(parse_spec(b2,&t0,&t1)) return -3;
      if(parse_spec(d2,&u0,&u1)) return -3;
      if(n < lastf) return -4;
      lastf = n;
      if(nch >= MAXCH) return -5;
      if(nch > 0 && ch_t0[nch-1][0]==t0 && ch_t1[nch-1][0]==t1 &&
         ch_t0[nch-1][1]==u0 && ch_t1[nch-1][1]==u1) continue;
      if(nch == 0 && t0==0 && t1==0 && u0==0 && u1==0) continue;
      ch_frame[nch]=n;
      ch_t0[nch][0]=t0; ch_t1[nch][0]=t1;
      ch_t0[nch][1]=u0; ch_t1[nch][1]=u1;
      nch++;
      continue;
    }
    {
      char *p = line;
      while(*p==' '||*p=='	'||*p==10||*p==13) p++;
      if(*p==0) continue;
      (void)e;
      return -6;
    }
  }
  fclose(f);
  if(!have_v || !have_g || !have_s) return -7;
  return 0;
}
static void apply_frame(long f){
  while(ch_idx < nch && ch_frame[ch_idx] <= f){
    cur_t0[0]=ch_t0[ch_idx][0]; cur_t1[0]=ch_t1[ch_idx][0];
    cur_t0[1]=ch_t0[ch_idx][1]; cur_t1[1]=ch_t1[ch_idx][1];
    ch_idx++;
  }
  pump_pad_set(0, cur_t0[0], cur_t1[0]);
  pump_pad_set(1, cur_t0[1], cur_t1[1]);
}
static unsigned long long ramhash(void){
  unsigned long long h = 1469598103934665603ULL;
  uint8_t *w = MEM + 0xFF0000;
  int i, j;
  for(i=0;i<65280;i++){ h ^= w[i]; h *= 1099511628211ULL; }
  for(j=0;j<8;j++){
    for(i=0;i<4;i++){ h ^= (cpu.D[j]>>(i*8))&0xFF; h *= 1099511628211ULL; }
    for(i=0;i<4;i++){ h ^= (cpu.A[j]>>(i*8))&0xFF; h *= 1099511628211ULL; }
  }
  h ^= cpu.SR & 0xFFFF; h *= 1099511628211ULL;
  h ^= (unsigned)cpu.cycles & 0xFFFFFFFF; h *= 1099511628211ULL;
  return h;
}
static FILE *hashfp = 0;
static const char *predump_path = 0;
static void dump_pre(void){
  FILE *wf = fopen(predump_path, "wb");
  if(wf){ fwrite(MEM + 0xFF0000, 1, 65536, wf); fclose(wf); }
}
static void replay_vblank(void){
  if(hashfp){ fprintf(hashfp, "pre  f=%ld h=%016llx D0=%08x A0=%08x", pump_frame + 1, ramhash(), cpu.D[0], cpu.A[0]); fputc(10, hashfp); }
  if(predump_path && pump_frame + 1 == pump_frame_limit) dump_pre();
  F_13f96_vblank_handler();
  if(hashfp){
    fprintf(hashfp, "post f=%ld h=%016llx D0=%08x A0=%08x A7=%08x SR=%04x cyc=%ld",
      pump_frame + 1, ramhash(), cpu.D[0], cpu.A[0], cpu.A[7], cpu.SR, cpu.cycles);
    fputc(10, hashfp);
  }
  if(hashfp) fflush(hashfp);
}

/* AUTO-TRAP-LOG (NES-port parity, 2026-12-08): any ml_trap/abort/SIGILL
   during the run lands in the trap branch of main instead of dying silent.
   We dump a trap log (frame, trap name/val, registers, RAM hash), a trimmed
   replay slice leading exactly to the trap frame, and a RAM snap. The
   per-frame hashlog (argv[5]) is the full trace. Rerun the slice to land
   back on the trap deterministically. */
static sigjmp_buf trap_jb;
static volatile int trap_sig = 0;
static int trap_armed = 0;
static void trap_handler(int s){ if(trap_armed){ trap_sig = s; siglongjmp(trap_jb, 1); } }
static void write_replay_slice(const char *src, const char *dst, long keep_through){
  if(!strcmp(src, dst)) return; /* rerunning a slice: already trimmed, never self-truncate */
  FILE *f = fopen(src, "r"); if(!f) return;
  FILE *o = fopen(dst, "w"); if(!o){ fclose(f); return; }
  char line[1024]; int n;
  while(fgets(line, sizeof(line), f)){
    char tmp[1024]; size_t k;
    for(k = 0; k + 1 < sizeof(tmp) && line[k]; k++) tmp[k] = line[k];
    tmp[k] = 0;
    { char *c = strchr(tmp, "#"[0]); if(c) *c = 0; }
    if(sscanf(tmp, " f %d", &n) == 1){ if(n > keep_through) continue; }
    fputs(line, o);
  }
  fclose(f); fclose(o);
}
static void write_hash_tail(FILE *lf, const char *hpath){
  FILE *f = fopen(hpath, "rb"); if(!f){ fprintf(lf, "hash_tail=unreadable\n"); return; }
  fseek(f, 0, SEEK_END); long sz = ftell(f);
  long cap = sz > 65536 ? 65536 : sz;
  fseek(f, sz - cap, SEEK_SET);
  static char buf[65537]; size_t nr = fread(buf, 1, (size_t)cap, f); fclose(f);
  buf[nr] = 0;
  int nl = 0; long i = (long)nr - 1;
  for(; i >= 0 && nl < 10; i--) if(buf[i] == 10) nl++;
  fprintf(lf, "hash_tail_last10:\n%s", buf + i + 1);
}
int main(int argc, char **argv){
  if(argc < 5){ printf("usage: boot_replay rom replay outfile frames [hashlog]"); fputc(10, stdout); return 1; }
  MEM = (uint8_t*)calloc(1 << 24, 1);
  if(!MEM) return 1;
  FILE *rf = fopen(argv[1], "rb");
  if(!rf){ printf("no rom"); fputc(10, stdout); return 1; }
  fread(MEM, 1, 1 << 24, rf); fclose(rf);
  int rc = load_replay(argv[2]);
  if(rc){ printf("bad replay rc=%d", rc); fputc(10, stdout); return 1; }
  long frames = atol(argv[4]);
  memset(&cpu, 0, sizeof(cpu));
  cpu.A[7] = RD32(0);
  cpu.SR = 0x2700;
  pump_enabled = 1;
  pump_frame_fn = apply_frame;
  pump_frame_applied = 0;
  apply_frame(0);
  pump_vblank_fn = replay_vblank;
  pump_frame_limit = frames;
  pump_jb_set = 1;
  if(argc > 5){ hashfp = fopen(argv[5], "w"); }
  if(argc > 6){ predump_path = argv[6]; }
  alarm(300);
  signal(SIGILL, trap_handler); signal(SIGABRT, trap_handler);
  signal(SIGBUS, trap_handler); signal(SIGSEGV, trap_handler);
  if(sigsetjmp(trap_jb, 1) == 0){
    trap_armed = 1;
    if(setjmp(pump_jb) == 0){
      F_200_reset();
      printf("RESET-RETURNED frame=%ld cycles=%ld", pump_frame, cpu.cycles); fputc(10, stdout);
    } else {
      printf("FRAME-LIMIT frame=%ld cycles=%ld", pump_frame, cpu.cycles); fputc(10, stdout);
    }
    trap_armed = 0;
  } else {
    long tf = pump_frame + 1;
    char logp[256], slp[256], rmp[256];
    snprintf(logp, sizeof(logp), "ml-trap-f%ld.log", tf);
    snprintf(slp, sizeof(slp), "ml-trap-f%ld.replay", tf);
    snprintf(rmp, sizeof(rmp), "ml-trap-f%ld.ram", tf);
    if(hashfp){ fclose(hashfp); hashfp = 0; }
    write_replay_slice(argv[2], slp, tf);
    { FILE *wf2 = fopen(rmp, "wb"); if(wf2){ fwrite(MEM + 0xFF0000, 1, 65536, wf2); fclose(wf2); } }
    { FILE *lf = fopen(logp, "w");
      if(lf){
        int tflag = ml_trap_flag();
        fprintf(lf, "ML-TRAP-REPORT v1\nsignal=%d\ntrap_frame=%ld\n", trap_sig, tf);
        if(tflag) fprintf(lf, "trap_name=%s\ntrap_val=%u\n", ml_trap_name, (unsigned)ml_trap_val);
        else fprintf(lf, "trap_name=(no-flag raw crash, see signal)\ntrap_val=0\n");
        fprintf(lf, "replay=%s\nreplay_slice=%s\n", argv[2], slp);
        fprintf(lf, "hashlog=%s\n", (argc > 5) ? argv[5] : "(none: rerun with hashlog path for full trace)");
        fprintf(lf, "D0=%08x D1=%08x D2=%08x D3=%08x D4=%08x D5=%08x D6=%08x D7=%08x\n", cpu.D[0], cpu.D[1], cpu.D[2], cpu.D[3], cpu.D[4], cpu.D[5], cpu.D[6], cpu.D[7]);
        fprintf(lf, "A0=%08x A1=%08x A2=%08x A3=%08x A4=%08x A5=%08x A6=%08x A7=%08x\n", cpu.A[0], cpu.A[1], cpu.A[2], cpu.A[3], cpu.A[4], cpu.A[5], cpu.A[6], cpu.A[7]);
        fprintf(lf, "SR=%04x PC=%08x cycles=%ld\n", cpu.SR, cpu.PC, cpu.cycles);
        fprintf(lf, "ram_hash=%016llx\n", ramhash());
        if(argc > 5) write_hash_tail(lf, argv[5]);
        fprintf(lf, "rerun=boot_play.elf <rom> %s <out> %ld <hashlog>\n", slp, tf);
        fclose(lf);
      } }
    printf("TRAP frame=%ld sig=%d trap=%s val=%u D0=%08x A0=%08x\n", tf, trap_sig, ml_trap_flag() ? ml_trap_name : "(noflag)", (unsigned)(ml_trap_flag() ? ml_trap_val : 0), cpu.D[0], cpu.A[0]);
    printf("wrote %s + %s + %s\n", logp, slp, rmp);
    return 3;
  }
  if(hashfp) fclose(hashfp);
  FILE *wf = fopen(argv[3], "wb");
  if(wf){ fwrite(MEM + 0xFF0000, 1, 65536, wf); fclose(wf); }
  printf("D0=%08x A0=%08x A7=%08x SR=%04x", cpu.D[0], cpu.A[0], cpu.A[7], cpu.SR); fputc(10, stdout);
  return 0;
}
