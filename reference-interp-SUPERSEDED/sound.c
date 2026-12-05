// sound.c - muted timing-faithful Z80/sound model for mlh-recomp.
//
// The user requires real sound timing (no skipping speeches/jingles) but
// silent working sessions. This model produces ZERO audio output by
// construction: it never opens an audio device, never writes samples, and
// discards YM2612/PSG writes. What it preserves is everything the 68k game
// logic can observe: Z80 RAM bytes, busreq/reset handshake, YM ready status,
// the $BD batch flag, and the four PCM status bytes ($BE/$CE/$DE/$EE) with
// sample-accurate end timing so sound_busy ($13D9C) stays busy for the same
// number of VBLANK ticks as on hardware/oracle.
//
// How it works:
// - 68k Z80 area (A00000-A0FFFF) is backed by z80_ram[0x2000] with BlastEm
//   mirroring (offset & 0x1FFF for <0x4000). YM area returns ready (0).
// - Busreq (A11100) and reset (A11200) are tracked; reads return the
//   hardware truth (!busack / !reset) so the driver's request/release
//   sequences behave.
// - Each VBLANK (sound_frame, called from vdp_on_frame before the 68k IRQ
//   handler runs driver_tick $17B20) advances playing PCM channels by the
//   Z80 mixer's per-tick output budget (184 raw / 182 DPCM outputs, matching
//   FRAME_T 59736 / period 324/327.5). Non-looping samples flip to $F0 when
//   their outputs run out; the 68k frees the voice next tick - the same tick
//   the real Z80's status write would land before the boundary.
// - Batch parsing happens when the 68k sets $BD=1 (end of driver_tick copy).
//   PCM triggers (4 x 12 bytes at batch+0x54) start/stop channels. Sample
//   lengths are measured from the ROM itself (header -> 0 terminator), with
//   bank-copy resolution identical to harness/mw_harness/sound_samples.py:
//   first set bank in mask, else bank 0. All MLH samples are codec 0/2.
//   Step (pitch) scales total outputs as L*256/step (raw) or L*2*256/step.
// - Sequences (ids < $12) need no Z80 help: they are sequenced entirely in
//   68k (seq_tick) which we already execute. FM/PSG change records affect
//   only (discarded) chip writes, never game progress, except via timing
//   already modeled in the T-state budget (ignored: <1 tick error, tuned
//   empirically below).
//
// Tuning vs oracle (play6 timeline, C644 speech flag):
// - v1 uses floor outs/per_tick + 1 free tick (ceil behavior via remaining).
// - If speeches still end early by K ticks vs oracle GDB snapshots, add
//   SOUND_EXTRA_TICKS (default 1) to each non-looping start.

#include <stdint.h>
#include <stdio.h>

extern uint8_t *mem; // 24-bit bus image; first 0x200000 is ROM
extern long vdp_frames;
static FILE *snd_log = 0;

uint8_t z80_ram[0x2000];
static int z80_busreq = 0; // 1 while 68k holds the bus (requested)
static int z80_reset = 1;  // 1 while Z80 held in reset
static int z80_bankreg = 0;

#define SOUND_EXTRA_TICKS 1
#define OUTS_RAW_PER_TICK 184
#define OUTS_DPCM_PER_TICK 182

typedef struct {
  int playing;   // Z80 status &1
  int codec;     // 0 raw, 2 dpcm
  int step;      // 8.8 pitch step (0x100 = normal)
  int remaining; // outputs left (total - consumed)
  int loop;      // bit0 loop -> never auto-ends
} pcm_ch_t;

static pcm_ch_t pcm[4];

void sound_init(void) {
  int i;
  for (i = 0; i < 0x2000; i++) z80_ram[i] = 0;
  z80_busreq = 0;
  z80_reset = 1;
  z80_bankreg = 0;
  if (!snd_log) snd_log = fopen("/data/data/com.termux/files/home/storage/AiAgent/mutant-league/scratch/sound.log", "w");
  for (i = 0; i < 4; i++) {
    pcm[i].playing = 0;
    pcm[i].codec = 0;
    pcm[i].step = 0x100;
    pcm[i].remaining = 0;
    pcm[i].loop = 0;
  }
  // Z80 status bytes idle
  z80_ram[0xBE] = 0;
  z80_ram[0xCE] = 0;
  z80_ram[0xDE] = 0;
  z80_ram[0xEE] = 0;
  z80_ram[0xBD] = 0;
}

// Measure a sample's data length in bytes from its header address.
// All MLH samples are codec 0/2 (header+1 is data); type1 (+2) handled.
static int sample_len_bytes(uint32_t hdr, int codec) {
  uint32_t p = hdr + (codec == 0 || codec == 2 ? 1 : 2);
  int len = 0;
  // Cap at 200KB (largest MLH sample ~15KB). ROM is 2MB; guard bounds.
  while (len < 200000) {
    if (p >= 0x200000) break;
    if (mem[p] == 0) break;
    p++;
    len++;
  }
  return len;
}

static void pcm_start(int k, uint32_t hdr, int loop, int step) {
  int codec;
  int len;
  int total;
  if (k < 0 || k > 3) return;
  if (hdr >= 0x200000) {
    // Outside ROM (should not happen for MLH samples): busy 1 tick.
    pcm[k].playing = 1;
    pcm[k].codec = 0;
    pcm[k].step = 0x100;
    pcm[k].remaining = OUTS_RAW_PER_TICK;
    pcm[k].loop = 0;
    z80_ram[0xBE + 0x10 * k] = 1;
    if (snd_log) fprintf(snd_log, "f=%ld start ch=%d hdr=BAD step=%d loop=%d total=%d (muted)\n", vdp_frames, k, step, loop, OUTS_RAW_PER_TICK);
    return;
  }
  codec = mem[hdr];
  if (codec != 0 && codec != 2) {
    // No type1 samples in this ROM; treat as short blip, never hang.
    pcm[k].playing = 1;
    pcm[k].codec = 0;
    pcm[k].step = 0x100;
    pcm[k].remaining = OUTS_RAW_PER_TICK;
    pcm[k].loop = 0;
    z80_ram[0xBE + 0x10 * k] = 1;
    if (snd_log) fprintf(snd_log, "f=%ld start ch=%d hdr=%06x codec=%d BAD step=%d loop=%d (muted)\n", vdp_frames, k, hdr & 0xFFFFFF, codec, step, loop);
    return;
  }
  len = sample_len_bytes(hdr, codec);
  if (step <= 0) step = 0x100;
  if (loop & 1) {
    pcm[k].playing = 1;
    pcm[k].codec = codec;
    pcm[k].step = step;
    pcm[k].remaining = 0x7fffffff;
    pcm[k].loop = 1;
    z80_ram[0xBE + 0x10 * k] = 1;
    if (snd_log) fprintf(snd_log, "f=%ld start ch=%d hdr=%06x codec=%d len=%d loop=1 step=%d (muted, loops)\n", vdp_frames, k, hdr & 0xFFFFFF, codec, len, step);
    return;
  }
  if (codec == 2)
    total = (len * 2 * 256) / step;
  else
    total = (len * 256) / step;
  total += SOUND_EXTRA_TICKS * (codec == 2 ? OUTS_DPCM_PER_TICK : OUTS_RAW_PER_TICK);
  if (total < 1) total = 1;
  pcm[k].playing = 1;
  pcm[k].codec = codec;
  pcm[k].step = step;
  pcm[k].remaining = total;
  pcm[k].loop = 0;
  z80_ram[0xBE + 0x10 * k] = 1;
  if (snd_log) fprintf(snd_log, "f=%ld start ch=%d hdr=%06x codec=%d len=%d step=%d total=%d (muted)\n", vdp_frames, k, hdr & 0xFFFFFF, codec, len, step, total);
}

static void pcm_stop(int k) {
  if (k < 0 || k > 3) return;
  pcm[k].playing = 0;
  pcm[k].remaining = 0;
  pcm[k].loop = 0;
  z80_ram[0xBE + 0x10 * k] = 0;
}

// Parse the 133-byte batch the 68k just copied to Z80 $38. Called when the
// 68k sets $BD=1. Muted: FM/PSG blocks are acknowledged (timing only) and
// discarded; PCM triggers start/stop channels.
static void sound_parse_batch(void) {
  int k;
  uint8_t batch_bank = z80_ram[0xBC]; // copy of $FFE734
  for (k = 0; k < 4; k++) {
    uint32_t o = 0x38 + 0x54 + 12 * k;
    uint8_t b0 = z80_ram[o];
    uint8_t b1 = z80_ram[o + 1];
    if (b0 & 0x80) continue;
    if (b1 & 0x80) {
      // Update: pitch in +2/+3, volume in +4. Track step for duration.
      if (!(z80_ram[o + 2] & 0x80)) {
        int step = (z80_ram[o + 2] << 8) | z80_ram[o + 3];
        if (step > 0) pcm[k].step = step;
      }
      continue;
    }
    if (b1 & 1) {
      uint32_t window = ((uint32_t)z80_ram[o + 6] << 8) | z80_ram[o + 7];
      uint32_t hdr = ((uint32_t)batch_bank << 15) | (window & 0x7FFF);
      int loop = z80_ram[o + 8];
      int step = ((int)z80_ram[o + 2] << 8) | z80_ram[o + 3];
      hdr &= 0xFFFFFF;
      pcm_start(k, hdr, loop, step);
    } else {
      pcm_stop(k);
    }
  }
  // Batch consumed instantly (Z80 clears $BD within the tick; the 68k never
  // observes a busy batch because processing (~5k T-states) << FRAME_T).
  z80_ram[0xBD] = 0;
}

// Advance one VBLANK of muted mixing. Called from vdp_on_frame before the
// 68k IRQ handler runs driver_tick, so ends are visible to the same tick's
// status checks - matching hardware where the Z80's write lands before the
// boundary.
void sound_frame(void) {
  int k;
  for (k = 0; k < 4; k++) {
    int per;
    if (!pcm[k].playing) continue;
    if (pcm[k].loop) continue;
    per = (pcm[k].codec == 2) ? OUTS_DPCM_PER_TICK : OUTS_RAW_PER_TICK;
    pcm[k].remaining -= per;
    if (pcm[k].remaining <= 0) {
      pcm[k].playing = 0;
      z80_ram[0xBE + 0x10 * k] = 0xF0; // ended: 68k clears to 0, frees voice
      if (snd_log) fprintf(snd_log, "f=%ld end ch=%d (muted)\n", vdp_frames, k);
    }
  }
}

// 68k bus accessors for the Z80 area (location = 68k addr & 0xFFFF,
// i.e. A00000-A0FFFF). YM area returns ready; nothing produces audio.
uint8_t sound_z80_read(uint32_t loc) {
  loc &= 0xFFFF;
  if (loc < 0x4000) return z80_ram[loc & 0x1FFF];
  if (loc < 0x6000) return 0; // YM2612 status: ready (muted, never busy)
  if (loc < 0x7F00) return 0xFF;
  return 0xFF;
}

void sound_z80_write(uint32_t loc, uint8_t v) {
  loc &= 0xFFFF;
  if (loc < 0x4000) {
    z80_ram[loc & 0x1FFF] = v;
    if ((loc & 0x1FFF) == 0xBD && v == 1) sound_parse_batch();
    return;
  }
  if (loc < 0x6000) return; // YM2612 data/address: discarded (muted)
  if (loc == 0x6000) {
    z80_bankreg = (z80_bankreg >> 1 | (int)v << 8) & 0x1FF;
    return;
  }
}

uint8_t sound_busreq_read(void) {
  // BlastEm: value = !busack (bit0 0 while 68k holds the bus).
  return z80_busreq ? 0 : 1;
}

void sound_busreq_write(uint8_t v) {
  z80_busreq = (v & 1) ? 1 : 0;
}

uint8_t sound_reset_read(void) { return z80_reset ? 0 : 1; }

void sound_reset_write(uint8_t v) {
  if (v & 1)
    z80_reset = 0;
  else {
    z80_reset = 1;
    // YM reset would also clear; muted so nothing to do.
  }
}
