#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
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
  if(setjmp(pump_jb) == 0){
    F_200_reset();
    printf("RESET-RETURNED frame=%ld cycles=%ld", pump_frame, cpu.cycles); fputc(10, stdout);
  } else {
    printf("FRAME-LIMIT frame=%ld cycles=%ld", pump_frame, cpu.cycles); fputc(10, stdout);
  }
  if(hashfp) fclose(hashfp);
  FILE *wf = fopen(argv[3], "wb");
  if(wf){ fwrite(MEM + 0xFF0000, 1, 65536, wf); fclose(wf); }
  printf("D0=%08x A0=%08x A7=%08x SR=%04x", cpu.D[0], cpu.A[0], cpu.A[7], cpu.SR); fputc(10, stdout);
  return 0;
}
