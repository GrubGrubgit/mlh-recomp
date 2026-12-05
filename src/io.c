#include "cpu.h"

// No-input IO model: 6-button pads on ports 1+2 (ports 0/1), nothing on EXT.
// Matches oracle (BlastEm) headless behavior: version 0xA0, TH-high 0xFF,
// TH-low 0xB3/0xB0/0xBF by 6-button TH-counter phase, pull-ups on inputs.
static uint8_t io_control[3] = {0, 0, 0};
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
    raw = 0; // TH1 / EXTRA, no buttons pressed
  } else {
    if (io_thcnt[p] == 2) raw = 0x0F;
    else if (io_thcnt[p] == 3) raw = 0x00;
    else raw = 0x0C;
  }
  uint8_t input = (uint8_t)(~raw);
  uint8_t c = io_control[p];
  uint8_t value = (uint8_t)((input & (uint8_t)(~c) & 0x3F) | (io_output[p] & c));
  uint8_t floating = (uint8_t)((uint8_t)(~0x3F) & (uint8_t)(~c));
  value |= (uint8_t)(out & floating);
  return value;
}
