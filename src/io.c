#include "cpu.h"

// No-input IO model: 6-button pads on ports 1+2 (ports 0/1), nothing on EXT.
// Matches oracle (BlastEm) headless behavior: version 0xA0, TH-high 0xFF,
// TH-low 0xB3/0xB0/0xBF by 6-button TH-counter phase, pull-ups on inputs.
static uint8_t io_control[3] = {0, 0, 0};
static uint8_t io_press_th0[3] = {0, 0, 0};
static uint8_t io_press_th1[3] = {0, 0, 0};
static uint8_t io_press_ex[3] = {0, 0, 0};
static uint8_t io_output[3] = {0, 0, 0};
static uint16_t io_thcnt[3] = {0, 0, 0};
static unsigned long long io_timeout[3] = {0, 0, 0};
#define IO_TH_TIMEOUT 56000ULL

static uint8_t io_get_out(int p) {
  uint8_t c = io_control[p];
  uint8_t o = io_output[p];
  return (uint8_t)(((c | 0x80) & o) | (uint8_t)(~c));
}

static void io_edge(int p, uint8_t old_out, uint8_t new_out) {
  if (((old_out ^ new_out) & 0x40) == 0) return;
  if (vdp_steps() >= io_timeout[p]) io_thcnt[p] = 0;
  if (new_out & 0x40) io_thcnt[p]++;
  io_timeout[p] = vdp_steps() + IO_TH_TIMEOUT;
}

void io_data_write(int p, uint8_t v) {
  if (p < 0 || p > 2) return;
  uint8_t old = io_get_out(p);
  io_output[p] = v;
  io_edge(p, old, io_get_out(p));
}

void io_control_write(int p, uint8_t v) {
  if (p < 0 || p > 2) return;
  uint8_t old = io_get_out(p);
  io_control[p] = v;
  io_edge(p, old, io_get_out(p));
}

uint8_t io_control_read(int p) {
  if (p < 0 || p > 2) return 0;
  return io_control[p];
}

uint8_t io_data_read(int p) {
  if (p < 0 || p > 2) return 0xFF;
  if (vdp_steps() >= io_timeout[p]) io_thcnt[p] = 0;
  uint8_t out = io_get_out(p);
  if (p == 2) return out; // EXT: nothing connected, floating pull-ups
  uint8_t th = out & 0x40;
  uint8_t raw;
  if (th) {
    raw = (io_thcnt[p] == 3) ? io_press_ex[p] : io_press_th1[p];
  } else {
    if (io_thcnt[p] == 2) raw = (uint8_t)(io_press_th0[p] | 0x0F);
    else if (io_thcnt[p] == 3) raw = (uint8_t)(io_press_th0[p] & 0x30);
    else raw = (uint8_t)(io_press_th0[p] | 0x0C);
  }
  uint8_t input = (uint8_t)(~raw);
  uint8_t c = io_control[p];
  uint8_t value = (uint8_t)((input & (uint8_t)(~c) & 0x3F) | (io_output[p] & c));
  uint8_t floating = (uint8_t)((uint8_t)(~0x3F) & (uint8_t)(~c));
  value |= (uint8_t)(out & floating);
  return value;
}

/* frame-scripted input: same event format as oracle frame scripts */
#include <stdio.h>
#include <string.h>
#define MAXEV 4096
static long ev_frame[MAXEV];
static int ev_port[MAXEV], ev_press[MAXEV];
static char ev_btn[MAXEV][16];
static int ev_n = 0, ev_i = 0;
static void ev_apply(int port, const char *btn, int press) {
  struct { const char *n; uint8_t v; int st; } tab[] = {
    {"up",0x01,0},{"down",0x02,0},{"left",0x04,1},{"right",0x08,1},
    {"a",0x10,2},{"b",0x10,3},{"c",0x20,3},{"start",0x20,2},
    {"x",0x04,4},{"y",0x02,4},{"z",0x01,4},{"mode",0x08,4},{0,0,-1}};
  int k; uint8_t v = 0; int st = -1;
  for (k = 0; tab[k].n; k++) if (!strcmp(btn, tab[k].n)) { v = tab[k].v; st = tab[k].st; break; }
  if (st < 0 || port < 0 || port > 2) return;
  if (st == 0) {
    if (press) { io_press_th0[port] |= v; io_press_th1[port] |= v; }
    else { io_press_th0[port] &= (uint8_t)~v; io_press_th1[port] &= (uint8_t)~v; }
  } else {
    uint8_t *m = (st == 4) ? &io_press_ex[port] : (st == 3) ? &io_press_th1[port] : &io_press_th0[port];
    if (press) *m |= v; else *m &= (uint8_t)~v;
  }
}
void io_script_load(const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) { printf("no script %s", path); putchar(10); return; }
  char ln[256];
  while (fgets(ln, sizeof ln, f) && ev_n < MAXEV) {
    long fr; char op[8]; int pad; char btn[16];
    if (sscanf(ln, "%ld %7s %d %15s", &fr, op, &pad, btn) != 4) continue;
    if (pad < 1 || pad > 2) continue;
    if (strcmp(op, "down") && strcmp(op, "up")) continue;
    ev_frame[ev_n] = fr; ev_port[ev_n] = pad - 1;
    ev_press[ev_n] = !strcmp(op, "down");
    strncpy(ev_btn[ev_n], btn, 15); ev_btn[ev_n][15] = 0;
    ev_n++;
  }
  fclose(f);
  printf("script %s: %d events", path, ev_n); putchar(10);
}
void io_script_frame(long frame) {
  while (ev_i < ev_n && ev_frame[ev_i] <= frame) {
    ev_apply(ev_port[ev_i], ev_btn[ev_i], ev_press[ev_i]);
    ev_i++;
  }
}
