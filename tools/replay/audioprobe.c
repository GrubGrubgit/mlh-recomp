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
    while(*tok==' '||*tok==9) tok++;
    char *e = tok + strlen(tok);
    while(e>tok && (e[-1]==' '||e[-1]==9||e[-1]==10||e[-1]==13)) e--;
    *e=0;
    if(add_btn(tok,t0,t1)) return -1;
    tok = strtok(0, ",");
  }
  return 0;
}
static int load_replay(const char *path){
  FILE *f = fopen(path, "r");
  if(!f) return -1;
  char line[512]; int lastf = -1;
  int have_v = 0, have_g = 0, have_s = 0;
  while(fgets(line, sizeof(line), f)){
    char *c = strchr(line, '#'); if(c) *c = 0;
    char a[64], b[64], d[64]; int n;
    if(sscanf(line, " v %63s", a) == 1){ if(strcmp(a,"1")) return -2; have_v = 1; continue; }
    if(sscanf(line, " game %63s", a) == 1){ have_g = 1; continue; }
    if(sscanf(line, " start %63s", a) == 1){ if(strcmp(a,"power-on")) return -2; have_s = 1; continue; }
    if(sscanf(line, " f %d p1 %63s p2 %63s", &n, b, d) == 3){
      uint8_t t0, t1, u0, u1; char b2[64], d2[64];
      strcpy(b2, b); strcpy(d2, d);
      if(parse_spec(b2,&t0,&t1)) return -3;
      if(parse_spec(d2,&u0,&u1)) return -3;
      if(n < lastf) return -4; lastf = n;
      if(nch >= MAXCH) return -5;
      if(nch > 0 && ch_t0[nch-1][0]==t0 && ch_t1[nch-1][0]==t1 && ch_t0[nch-1][1]==u0 && ch_t1[nch-1][1]==u1) continue;
      if(nch == 0 && t0==0 && t1==0 && u0==0 && u1==0) continue;
      ch_frame[nch]=n; ch_t0[nch][0]=t0; ch_t1[nch][0]=t1; ch_t0[nch][1]=u0; ch_t1[nch][1]=u1; nch++;
      continue;
    }
    { char *p = line; while(*p==' '||*p==9||*p==10||*p==13) p++; if(*p==0) continue; return -6; }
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
static FILE *audfp = 0;
static FILE *chfp = 0;
static FILE *stfp = 0;
static FILE *dzfp = 0;
static uint64_t aprev = 0;
static int16_t pcm[735];
static void audio_vblank(void){
  F_13f96_vblank_handler();
  uint64_t cur = (uint64_t)pump_mclk();
  uint64_t span = cur > aprev ? cur - aprev : 0;
  uint64_t nch2 = span / 900000ull;
  if(nch2 < 1) nch2 = 1;
  uint64_t i;
  for(i = 0; i < nch2; i++){
    uint64_t t0 = aprev + span * i / nch2;
    uint64_t t1 = aprev + span * (i + 1) / nch2;
    syn_render_frame(t0, t1, pcm);
  }
  aprev = cur;
  if(audfp) fwrite(pcm, 2, 735, audfp);
  { unsigned char mask = 0; int c, sl;
    for(c = 0; c < 6; c++){ for(sl = 0; sl < 4; sl++){ if(SYN.op[c*4+sl].state){ mask |= (unsigned char)(1u << c); break; } } }
    if(chfp) fputc(mask, chfp); }
  { static unsigned long pz = 0, py = 0; unsigned long dz = Z80.ym_writes - pz, dy = pump_cnt_ym - py; pz = Z80.ym_writes; py = pump_cnt_ym;
    if(dzfp){ fputc(dz > 255 ? 255 : (int)dz, dzfp); fputc(dy > 255 ? 255 : (int)dy, dzfp); } }
  { unsigned char ps = 0;
    int i; for(i = 0; i < 4; i++){ if(SYN.psg_vol[i] < 15) ps |= (unsigned char)(1u << i); }
    if(SYN.dac_en) ps |= 0x10;
    if(stfp) fputc(ps, stfp); }
}
int main(int argc, char **argv){
  if(argc < 5){ printf("usage: audioprobe rom replay audioraw frames"); fputc(10, stdout); return 1; }
  MEM = (uint8_t*)calloc(1 << 24, 1); if(!MEM) return 1;
  FILE *rf = fopen(argv[1], "rb"); if(!rf){ printf("no rom"); fputc(10, stdout); return 1; }
  fread(MEM, 1, 1 << 24, rf); fclose(rf);
  int rc = load_replay(argv[2]); if(rc){ printf("bad replay rc=%d", rc); fputc(10, stdout); return 1; }
  long frames = atol(argv[4]);
  audfp = fopen(argv[3], "wb"); if(!audfp) return 1;
  chfp = fopen("chanmask.bin", "wb");
  stfp = fopen("psgstate.bin", "wb");
  dzfp = fopen("ymsrc.bin", "wb");
  memset(&cpu, 0, sizeof(cpu));
  cpu.A[7] = RD32(0); cpu.SR = 0x2700; pump_enabled = 1;
  pump_frame_fn = apply_frame; pump_frame_applied = 0; apply_frame(0);
  pump_vblank_fn = audio_vblank; pump_frame_limit = frames; pump_jb_set = 1;
  alarm(1200);
  if(setjmp(pump_jb) == 0){ F_200_reset(); printf("RESET-RETURNED"); fputc(10, stdout); }
    else printf("FRAME-LIMIT frame=%ld ym=%lu trapped=%d trap_pc=%04x trap_op=%02x trapex=%02x romhi=%lu\n", pump_frame, Z80.ym_writes, (int)Z80.trapped, Z80.trap_pc, Z80.trap_op, Z80.trap_ex, z80_bank_romhi);
  fputc(10, stdout);
  fclose(audfp);
  return 0;
}
