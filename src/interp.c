#include "cpu.h"

uint8_t *mem = 0;
uint32_t usp_val = 0;
cpu_t cpu;
uint64_t steps = 0;
unsigned long long vdp_steps(void) { return steps; }
int stop_flag = 0;
char stop_msg[256];
unsigned char pc_hist[1<<20];
FILE *trace_fp = 0;
long trace_start = 0;
static inline void write_sr(uint32_t v) { v &= 0xFFFF; int o = (cpu.sr >> 13) & 1, n = (v >> 13) & 1; if (o != n) { uint32_t tmp = cpu.a[7]; cpu.a[7] = usp_val; usp_val = tmp; } cpu.sr = v; }

static inline uint16_t fetch16(void) { uint16_t v = mread16(cpu.pc); cpu.pc += 2; return v; }
static inline uint32_t fetch32(void) { uint32_t v = mread32(cpu.pc); cpu.pc += 4; return v; }

typedef struct { int is_reg; int is_areg; int is_imm; int reg; uint32_t addr; uint32_t imm; int size; } ea_t;

static uint32_t read_ea(ea_t e) {
  if (e.is_imm) return e.size == 4 ? e.imm : e.size == 2 ? e.imm & 0xFFFF : e.imm & 0xFF;
  if (e.is_reg) {
    uint32_t v = cpu.d[e.reg];
    return e.size == 4 ? v : e.size == 2 ? v & 0xFFFF : v & 0xFF;
  }
  if (e.is_areg) {
    uint32_t w = cpu.a[e.reg];
    return e.size == 4 ? w : e.size == 2 ? w & 0xFFFF : w & 0xFF;
  }
  if (e.size == 4) return mread32(e.addr);
  if (e.size == 2) return mread16(e.addr);
  return mread8(e.addr);
}
static void write_ea(ea_t e, uint32_t v) {
  if (e.is_reg) {
    if (e.size == 4) cpu.d[e.reg] = v;
    else if (e.size == 2) cpu.d[e.reg] = (cpu.d[e.reg] & 0xFFFF0000) | (v & 0xFFFF);
    else cpu.d[e.reg] = (cpu.d[e.reg] & 0xFFFFFF00) | (v & 0xFF);
    return;
  }
  if (e.is_areg) {
    if (e.size == 4) cpu.a[e.reg] = v;
    else if (e.size == 2) cpu.a[e.reg] = (cpu.a[e.reg] & 0xFFFF0000) | (v & 0xFFFF);
    else cpu.a[e.reg] = (cpu.a[e.reg] & 0xFFFFFF00) | (v & 0xFF);
    return;
  }
  if (e.size == 4) mwrite32(e.addr, v);
  else if (e.size == 2) mwrite16(e.addr, v);
  else mwrite8(e.addr, v);
}

static ea_t resolve_ea(int mode, int reg, int size) {
  ea_t e; e.is_reg = 0; e.is_areg = 0; e.is_imm = 0; e.reg = 0; e.addr = 0; e.imm = 0; e.size = size;
  switch (mode) {
    case 0: e.is_reg = 1; e.reg = reg; return e;
    case 1: e.is_areg = 1; e.reg = reg; e.addr = cpu.a[reg]; return e;
    case 2: e.addr = cpu.a[reg]; return e;
    case 3: e.addr = cpu.a[reg]; cpu.a[reg] += reg == 7 && size == 1 ? 2 : size; return e;
    case 4:
      cpu.a[reg] -= reg == 7 && size == 1 ? 2 : size;
      e.addr = cpu.a[reg]; return e;
    case 5: { uint16_t ext = fetch16(); e.addr = cpu.a[reg] + (int16_t)ext; return e; }
    case 6: {
      uint16_t ext = fetch16();
      uint32_t base = reg == 7 ? cpu.pc - 2 : cpu.a[reg];
      int xn = (ext >> 12) & 7;
      int wl = (ext >> 11) & 1;
      int sc = (ext >> 9) & 3;
      int8_t d8 = (int8_t)(ext & 0xFF);
      uint32_t xnv = (ext & 0x8000) ? cpu.a[xn] : cpu.d[xn];
      if (!wl) xnv = (uint32_t)(int32_t)(int16_t)xnv;
      e.addr = base + (xnv << sc) + d8;
      return e;
    }
    default: {
      if (reg == 0) { e.addr = (uint32_t)(int32_t)(int16_t)fetch16(); return e; }
      if (reg == 1) { e.addr = fetch32(); return e; }
      if (reg == 2) { uint16_t dw = fetch16(); e.addr = cpu.pc - 2 + (int16_t)dw; return e; }
      if (reg == 3) {
        uint16_t ext = fetch16();
        uint32_t base = cpu.pc - 2;
        int xn = (ext >> 12) & 7;
        int wl = (ext >> 11) & 1;
        int sc = (ext >> 9) & 3;
        int8_t d8 = (int8_t)(ext & 0xFF);
        uint32_t xnv = (ext & 0x8000) ? cpu.a[xn] : cpu.d[xn];
        if (!wl) xnv = (uint32_t)(int32_t)(int16_t)xnv;
        e.addr = base + (xnv << sc) + d8;
        return e;
      }
      e.is_imm = 1;
      e.imm = size == 4 ? fetch32() : fetch16();
      return e;
    }
  }
}

static void op_unimpl(uint16_t op) {
  snprintf(stop_msg, sizeof(stop_msg), "unimplemented %04x at %06x", op, (cpu.pc - 2) & 0xFFFFFF);
  stop_flag = 1;
}

static void alu_op(int kind, uint32_t s, uint32_t d, int sz, uint32_t *out) {
  switch (kind) {
    case 0: do_add(d, s, sz, out); return;
    case 1: do_sub(d, s, sz, out); return;
    case 2: { uint32_t m = sz == 4 ? 0xFFFFFFFFu : sz == 2 ? 0xFFFFu : 0xFFu;
      uint32_t r = (d - s) & m; set_f(86, 0); set_f(67, 0); set_nz(r, sz); *out = r; return; }
    case 3: { uint32_t m = sz == 4 ? 0xFFFFFFFFu : sz == 2 ? 0xFFFFu : 0xFFu;
      uint32_t r = (d & s) & m; set_f(86, 0); set_f(67, 0); set_nz(r, sz); *out = r; return; }
    case 4: { uint32_t m = sz == 4 ? 0xFFFFFFFFu : sz == 2 ? 0xFFFFu : 0xFFu;
      uint32_t r = (d | s) & m; set_f(86, 0); set_f(67, 0); set_nz(r, sz); *out = r; return; }
    default: { uint32_t m = sz == 4 ? 0xFFFFFFFFu : sz == 2 ? 0xFFFFu : 0xFFu;
      uint32_t r = (d ^ s) & m; set_f(86, 0); set_f(67, 0); set_nz(r, sz); *out = r; return; }
  }
}

static void exec_b(uint16_t op);
static void do_irq(int level, uint32_t vec_addr) {
  uint32_t vec = mread32(vec_addr) & 0xFFFFFF;
  if (!(cpu.sr & 0x2000)) { uint32_t tt = cpu.a[7]; cpu.a[7] = usp_val; usp_val = tt; }
  { uint32_t s = cpu.sr;
    cpu.a[7] -= 4; mwrite32(cpu.a[7], cpu.pc);
    cpu.a[7] -= 2; mwrite16(cpu.a[7], s);
    cpu.sr = (s & 0x001F) | 0x2000 | ((uint32_t)level << 8); }
  cpu.pc = vec;
  vdp_on_frame();
}
void exec_one(void) {
  uint32_t pc0 = cpu.pc & 0xFFFFFF;
  if (pc0 < 0x200000) pc_hist[pc0>>1] = 1;
  extern long vdp_frames;
  if (trace_fp && steps >= (uint64_t)trace_start) {
    fprintf(trace_fp, "%06x\n", pc0);
    if ((steps & 0xFFFFF) == 0 && ftell(trace_fp) > 536870912L) {
      fclose(trace_fp); trace_fp = 0;
      printf("trace capped at 512MB (disk-floor guard)\n");
    }
  }
  steps++;
  { static unsigned long long last_vb = (unsigned long long)-1;
    unsigned long long fr = steps / (262ULL * 2001ULL);
    unsigned long long ln = (steps / 2001ULL) % 262ULL;
    if (ln >= 224 && fr != last_vb) { if (((cpu.sr >> 8) & 7) < 6) { do_irq(6, 0x78); last_vb = fr; } }
    if (ln < 224) last_vb = (unsigned long long)-1; }
  uint16_t op = fetch16();
  uint16_t nib = op >> 12;
  if (nib == 1 || nib == 2 || nib == 3) {
    int sz = nib == 1 ? 1 : nib == 3 ? 2 : 4;
    int dreg = (op >> 9) & 7, dmode = (op >> 6) & 7;
    ea_t s = resolve_ea((op >> 3) & 7, op & 7, sz);
    uint32_t v = read_ea(s);
    if (dmode == 0) {
      if (sz == 4) cpu.d[dreg] = v;
      else if (sz == 2) cpu.d[dreg] = (cpu.d[dreg] & 0xFFFF0000) | v;
      else cpu.d[dreg] = (cpu.d[dreg] & 0xFFFFFF00) | v;
    } else if (dmode == 1) {
      cpu.a[dreg] = sz == 4 ? v : (uint32_t)(int32_t)(sz == 2 ? (int16_t)v : (int8_t)v);
    } else {
      ea_t d = resolve_ea(dmode, dreg, sz);
      write_ea(d, v);
    }
    if (dmode != 1) { set_f(86, 0); set_f(67, 0); set_nz(v, sz); } // MOVEA (An dest) leaves CCR alone
    return;
  }
  if ((op & 0xF1C0) == 0x41C0) {
    ea_t s = resolve_ea((op >> 3) & 7, op & 7, 4);
    cpu.a[(op >> 9) & 7] = s.addr;
    return;
  }
  if ((op & 0xF1C0) == 0x2040 || (op & 0xF1C0) == 0x3040) {
    int sz = (op & 0x1000) ? 2 : 4;
    ea_t s = resolve_ea((op >> 3) & 7, op & 7, sz);
    uint32_t v = read_ea(s);
    cpu.a[(op >> 9) & 7] = sz == 4 ? v : (uint32_t)(int32_t)(int16_t)v;
    return;
  }
  if ((op & 0xFFF8) == 0x4840) {
    uint32_t t = cpu.d[op & 7]; cpu.d[op & 7] = (t >> 16) | (t << 16); return;
  }
  if ((op & 0xFFC0) == 0x4840) {
    ea_t s = resolve_ea((op >> 3) & 7, op & 7, 4);
    cpu.a[7] -= 4; mwrite32(cpu.a[7], s.addr); return;
  }
  if ((op & 0xFF00) == 0x4200) {
    int f = (op >> 6) & 3;
    int sz = f == 0 ? 1 : f == 1 ? 2 : 4;
    ea_t d = resolve_ea((op >> 3) & 7, op & 7, sz);
    write_ea(d, 0);
    set_f(86, 0); set_f(67, 0); set_f(78, 0); set_f(90, 1);
    return;
  }
  if ((op & 0xF100) == 0xC100) {
    int rx = (op >> 9) & 7, ry = op & 7, om = (op >> 3) & 0x1F;
    if (om == 8) { uint32_t t = cpu.d[rx]; cpu.d[rx] = cpu.d[ry]; cpu.d[ry] = t; return; }
    if (om == 9) { uint32_t t = cpu.a[rx]; cpu.a[rx] = cpu.a[ry]; cpu.a[ry] = t; return; }
    if (om == 17) { uint32_t t = cpu.d[rx]; cpu.d[rx] = cpu.a[ry]; cpu.a[ry] = t; return; }
  }
  if ((op & 0xF000) == 0xD000 || (op & 0xF000) == 0x9000 || (op & 0xF000) == 0xB000) {
    if ((op & 0xF000) == 0xB000 && ((op >> 6) & 7) >= 4 && ((op >> 6) & 7) <= 6) { if ((op & 0xF1F8) == 0xB108) { op_unimpl(op); return; } exec_b(op); return; }
    int isadd = (op & 0xF000) == 0xD000;
    int issub = (op & 0xF000) == 0x9000;
    int om = (op >> 6) & 7;
    int rx = (op >> 9) & 7;
    if (om == 3 || om == 7) {
      int sz = om == 3 ? 2 : 4;
      ea_t s = resolve_ea((op >> 3) & 7, op & 7, sz);
      uint32_t v = read_ea(s);
      uint32_t vv = sz == 4 ? v : (uint32_t)(int32_t)(int16_t)v;
      if (!isadd && !issub) { uint32_t r; do_sub(cpu.a[rx], vv, 4, &r); return; }
      if (issub) cpu.a[rx] = cpu.a[rx] - vv; else cpu.a[rx] = cpu.a[rx] + vv;
      return;
    }
    if (!isadd && !issub) {
      int sz = om == 0 ? 1 : om == 1 ? 2 : 4;
      ea_t s = resolve_ea((op >> 3) & 7, op & 7, sz);
      uint32_t v = read_ea(s), r;
      do_sub(cpu.d[rx], v, sz, &r);
      (void)r;
      return;
    }
    int sz = (om & 3) == 0 ? 1 : (om & 3) == 1 ? 2 : 4;
    if (om & 4) {
      if (!isadd && !issub) { op_unimpl(op); return; }
      sz = om == 4 ? 1 : om == 5 ? 2 : 4;
      ea_t d = resolve_ea((op >> 3) & 7, op & 7, sz);
      uint32_t v = read_ea(d), r;
      if (isadd) do_add(v, cpu.d[rx], sz, &r); else do_sub(v, cpu.d[rx], sz, &r);
      write_ea(d, r);
      return;
    }
    ea_t s = resolve_ea((op >> 3) & 7, op & 7, sz);
    uint32_t v = read_ea(s), r;
    if (isadd) do_add(cpu.d[rx], v, sz, &r); else do_sub(cpu.d[rx], v, sz, &r);
    if (sz == 4) cpu.d[rx] = r;
    else if (sz == 2) cpu.d[rx] = (cpu.d[rx] & 0xFFFF0000) | r;
    else cpu.d[rx] = (cpu.d[rx] & 0xFFFFFF00) | r;
    return;
  }
  exec_b(op);
}

static void exec_b(uint16_t op) {
  if ((op & 0xFF00) == 0x4A00 && op != 0x4AFC) {
    int f = (op >> 6) & 3;
    if (f == 3) { snprintf(stop_msg, sizeof(stop_msg), "bad tst size at %06x", (cpu.pc - 2) & 0xFFFFFF); stop_flag = 1; return; }
    int sz = f == 0 ? 1 : f == 1 ? 2 : 4;
    uint32_t v = read_ea(resolve_ea((op >> 3) & 7, op & 7, sz));
    set_f(86, 0); set_f(67, 0); set_nz(v, sz);
    return;
  }
    if ((op & 0xF1C8) == 0x0108 || (op & 0xF1C8) == 0x0148 || (op & 0xF1C8) == 0x0188 || (op & 0xF1C8) == 0x01C8) {
    int dn = (op >> 9) & 7, an = op & 7, toreg = ((op >> 7) & 1) == 0, islong = (op >> 6) & 1;
    int32_t disp = (int16_t)fetch16();
    uint32_t base = cpu.a[an] + disp;
    int k, n = islong ? 4 : 2;
    if (toreg) { uint32_t v = 0;
      for (k = 0; k < n; k++) v = (v << 8) | mread8(base + k * 2);
      if (islong) cpu.d[dn] = v; else cpu.d[dn] = (cpu.d[dn] & 0xFFFF0000) | v;
    } else { uint32_t v = cpu.d[dn];
      for (k = 0; k < n; k++) mwrite8(base + k * 2, (v >> ((n - 1 - k) * 8)) & 0xFF); }
    return;
  }
    if ((op & 0xF1C0) == 0x0100 || (op & 0xF1C0) == 0x0140 || (op & 0xF1C0) == 0x0180 || (op & 0xF1C0) == 0x01C0) {
    int bn = cpu.d[(op >> 9) & 7];
    int mode = (op >> 3) & 7, isdn = mode == 0;
    int nb = isdn ? (bn & 31) : (bn & 7);
    ea_t d = resolve_ea(mode, op & 7, isdn ? 4 : 1);
    uint32_t v = read_ea(d);
    set_f(90, ((v >> nb) & 1) == 0);
    int sub = (op >> 6) & 3;
    if (sub == 1) v ^= (isdn ? (1u << nb) : (1 << nb));
    else if (sub == 2) v &= ~(isdn ? (1u << nb) : (1 << nb));
    else if (sub == 3) v |= (isdn ? (1u << nb) : (1 << nb));
    if (sub != 0) write_ea(d, v);
    return;
  }
  if ((op & 0xFFC0) == 0x0800 || (op & 0xFFC0) == 0x0840 || (op & 0xFFC0) == 0x0880 || (op & 0xFFC0) == 0x08C0) {
    int mode = (op >> 3) & 7, isdn = mode == 0;
    uint32_t bn = fetch16();
    int nb = isdn ? (bn & 31) : (bn & 7);
    ea_t d = resolve_ea(mode, op & 7, isdn ? 4 : 1);
    uint32_t v = read_ea(d);
    set_f(90, ((v >> nb) & 1) == 0);
    int sub = (op >> 6) & 3;
    if (sub == 1) v ^= (isdn ? (1u << nb) : (1 << nb));
    else if (sub == 2) v &= ~(isdn ? (1u << nb) : (1 << nb));
    else if (sub == 3) v |= (isdn ? (1u << nb) : (1 << nb));
    if (sub != 0) write_ea(d, v);
    return;
  }
    if ((op & 0xF000) == 0xE000) {
    int ismem = ((op & 0x00C0) == 0x00C0) && ((op & 0x0038) != 0x0000) && ((op & 0x0038) != 0x0008);
    if (((op >> 6) & 3) == 3 && !((op & 0x00C0) == 0x00C0)) { op_unimpl(op); return; }
    if ((op & 0x00C0) == 0x00C0 && ((op >> 9) & 7) <= 7 && (((op >> 6) & 7) == 3 || ((op >> 6) & 7) == 7 || ((op >> 6) & 7) == 2 || ((op >> 6) & 7) == 6)) {
      ea_t d = resolve_ea((op >> 3) & 7, op & 7, 2);
      uint32_t v = read_ea(d);
      int out = 0, ov = 0, vv = 0;
      int midx = (((op >> 9) & 3) << 1) | ((op >> 8) & 1);
      switch (midx) {
        case 0: out = v & 0x8000; ov = v & 1; v = (v >> 1) | out; break;
        case 1: out = (v >> 15) & 1; v = ((v << 1) & 0xFFFF); vv = (out != ((v >> 15) & 1)); ov = out; break;
        case 2: out = 0; ov = v & 1; v = (v >> 1) & 0x7FFF; break;
        case 3: ov = (v >> 15) & 1; v = ((v << 1) & 0xFFFF); break;
        case 4: out = flag(88); ov = v & 1; v = (v >> 1) | (out << 15); break;
        case 5: out = flag(88); ov = (v >> 15) & 1; v = ((v << 1) & 0xFFFF) | out; break;
        case 6: ov = v & 1; v = ((v >> 1) | ((v & 1) << 15)) & 0xFFFF; break;
        default: ov = (v >> 15) & 1; v = (((v << 1) | ((v >> 15) & 1))) & 0xFFFF; break;
      }
      if (midx < 6) set_f(88, ov);
      set_f(67, ov); set_f(86, (midx == 1) ? vv : 0); set_nz(v, 2);
      write_ea(d, v); return;
    }
    { int cr = (op >> 9) & 7, dr = (op >> 8) & 1, szb = (op >> 6) & 3, ir = (op >> 5) & 1, tp = (op >> 3) & 3, reg = op & 7;
    if (szb == 3) { op_unimpl(op); return; }
    int sz = szb == 0 ? 1 : szb == 1 ? 2 : 4;
    uint32_t c = ir ? (cpu.d[cr] & 63) : (cr == 0 ? 8 : cr);
    uint32_t vw = sz == 4 ? cpu.d[reg] : sz == 2 ? cpu.d[reg] & 0xFFFF : cpu.d[reg] & 0xFF;
    uint32_t mask = sz == 4 ? 0xFFFFFFFFu : sz == 2 ? 0xFFFFu : 0xFFu;
    uint32_t msb = sz == 4 ? 0x80000000u : sz == 2 ? 0x8000u : 0x80u;
    uint32_t w = sz == 1 ? 8 : sz == 2 ? 16 : 32;
    if (c == 0) { set_nz(vw, sz); return; }
    uint32_t cc = c % 64; if (cc == 0) cc = 64;
    uint32_t r = vw, outb = 0, i, changed = 0, origmsb = (vw & msb) != 0;
    if (tp == 0 && !dr) { for (i = 0; i < cc; i++) { outb = r & 1; r = (r >> 1) | (r & msb); } set_f(88, outb); set_f(67, outb); set_f(86, 0); }
    else if (tp == 0) { for (i = 0; i < cc; i++) { if (((r & msb) != 0) != origmsb || ((r >> (w - 1)) & 1) != ((r >> (w - 1)) & 1)) {} outb = (r >> (w - 1)) & 1; if (outb != ((r >> (w - 1)) & 1)) changed = 1; r = ((r << 1) & mask); if ((r & msb) != (origmsb ? msb : 0)) changed = 1; } set_f(88, outb); set_f(67, outb); set_f(86, (origmsb != ((r & msb) != 0)) || changed); }
    else if (tp == 1 && !dr) { for (i = 0; i < cc; i++) { outb = r & 1; r >>= 1; } r &= mask; set_f(88, outb); set_f(67, outb); set_f(86, 0); }
    else if (tp == 1) { for (i = 0; i < cc; i++) { outb = (r >> (w - 1)) & 1; r = ((r << 1) & mask); } set_f(88, outb); set_f(67, outb); set_f(86, 0); }
    else if (tp == 2 && !dr) { for (i = 0; i < cc; i++) { uint32_t nx = flag(88); outb = r & 1; r = (r >> 1) | (nx ? msb : 0); } set_f(88, outb); set_f(67, outb); set_f(86, 0); }
    else if (tp == 2) { for (i = 0; i < cc; i++) { uint32_t nx = flag(88); outb = (r >> (w - 1)) & 1; r = ((r << 1) & mask) | nx; } set_f(88, outb); set_f(67, outb); set_f(86, 0); }
    else if (!dr) { for (i = 0; i < cc; i++) { outb = r & 1; r = ((r >> 1) | (outb ? msb : 0)) & mask; } set_f(67, outb); }
    else { for (i = 0; i < cc; i++) { outb = (r >> (w - 1)) & 1; r = (((r << 1) | outb) & mask); } set_f(67, outb); }
    if (sz == 4) cpu.d[reg] = r; else if (sz == 2) cpu.d[reg] = (cpu.d[reg] & 0xFFFF0000) | r; else cpu.d[reg] = (cpu.d[reg] & 0xFFFFFF00) | r;
    set_nz(r, sz);
    return; }
  }
    if (((op & 0xF100) == 0x5000 || ((op & 0xF100) == 0x5100 && (op & 0xF0F8) != 0x50C8)) && (op & 0x00C0) != 0x00C0) {
    int issub = (op & 0x0100) != 0;
    int data = (op >> 9) & 7; if (data == 0) data = 8;
    int f = (op >> 6) & 3;
    if (f == 3) { op_unimpl(op); return; }
    int mode = (op >> 3) & 7;
    if (mode == 1) { if (f == 0) { op_unimpl(op); return; }
      int sz = f == 1 ? 2 : 4;
      uint32_t av = cpu.a[op & 7];
      cpu.a[op & 7] = issub ? av - data : av + data;
      return; }
    int sz = f == 0 ? 1 : f == 1 ? 2 : 4;
    ea_t d = resolve_ea(mode, op & 7, sz);
    uint32_t v = read_ea(d), r;
    if (issub) do_sub(v, data, sz, &r); else do_add(v, data, sz, &r);
    write_ea(d, r);
    return;
  }
  if ((op & 0xFFF8) == 0x4E50) {
    int an = op & 7;
    cpu.a[7] -= 4; mwrite32(cpu.a[7], cpu.a[an]);
    cpu.a[an] = cpu.a[7];
    { int16_t dd = (int16_t)fetch16(); cpu.a[7] += (int32_t)dd; }
    return;
  }
  if ((op & 0xFFF8) == 0x4E58) {
    int an = op & 7;
    cpu.a[7] = cpu.a[an];
    cpu.a[an] = mread32(cpu.a[7]); cpu.a[7] += 4;
    return;
  }
  if ((op & 0xFFF0) == 0x4E60) {
    if (op & 8) cpu.a[op & 7] = usp_val; else usp_val = cpu.a[op & 7];
    return;
  }
  if ((op & 0xFFC0) == 0x40C0) { ea_t d = resolve_ea((op >> 3) & 7, op & 7, 2); write_ea(d, cpu.sr); return; }
  if ((op & 0xFFC0) == 0x42C0) { ea_t d = resolve_ea((op >> 3) & 7, op & 7, 2); write_ea(d, cpu.sr & 0xFF); return; }
  if ((op & 0xFFC0) == 0x44C0) { uint32_t v = read_ea(resolve_ea((op >> 3) & 7, op & 7, 1)); cpu.sr = (cpu.sr & 0xFF00) | (v & 0xFF); return; }
  if ((op & 0xFFC0) == 0x46C0) { uint32_t v = read_ea(resolve_ea((op >> 3) & 7, op & 7, 2)); write_sr(v); return; }
  if ((op >> 12) == 6) {
    int cond = (op >> 8) & 0xF;
    int low = op & 0xFF;
    if (low != 0 && low != 0xFF) { if (cond_true(cond) || cond < 2) { int cond2 = cond;
      if (cond2 == 0) cpu.pc = cpu.pc + (int8_t)low;
      else if (cond2 == 1) { cpu.a[7] -= 4; mwrite32(cpu.a[7], cpu.pc); cpu.pc = cpu.pc + (int8_t)low; }
      else if (cond_true(cond2)) cpu.pc = cpu.pc + (int8_t)low; } return; }
    int32_t disp = low == 0 ? (int16_t)fetch16() : (int32_t)fetch32();
    int adj = low == 0 ? 2 : 4;
    if (cond == 0) { cpu.pc = (cpu.pc - adj) + disp; return; }
    if (cond == 1) { cpu.a[7] -= 4; mwrite32(cpu.a[7], cpu.pc); cpu.pc = (cpu.pc - adj) + disp; return; }
    if (cond_true(cond)) cpu.pc = (cpu.pc - adj) + disp;
    return;
  }
  if ((op & 0xFFC0) == 0x4EC0) { ea_t e = resolve_ea((op >> 3) & 7, op & 7, 4); cpu.pc = e.addr & 0xFFFFFF; return; }
  if ((op & 0xFFC0) == 0x4E80) {
    ea_t e = resolve_ea((op >> 3) & 7, op & 7, 4);
    uint32_t t = e.addr & 0xFFFFFF;
    cpu.a[7] -= 4; mwrite32(cpu.a[7], cpu.pc); cpu.pc = t; return;
  }
  if (op == 0x4E75) { cpu.pc = mread32(cpu.a[7]) & 0xFFFFFF; cpu.a[7] += 4; return; }
  if (op == 0x4E77) { cpu.sr = (cpu.sr & 0xFF00) | (mread16(cpu.a[7]) & 0xFF); cpu.a[7] += 2; cpu.pc = mread32(cpu.a[7]) & 0xFFFFFF; cpu.a[7] += 4; return; }
  if (op == 0x4E73) { uint32_t s = mread16(cpu.a[7]) & 0xFFFF; uint32_t p2 = mread32(cpu.a[7]+2) & 0xFFFFFF; int o = (cpu.sr >> 13) & 1, n = (s >> 13) & 1; if (o && !n) { cpu.a[7] += 6; uint32_t ssp = cpu.a[7]; cpu.a[7] = usp_val; usp_val = ssp; cpu.sr = s; cpu.pc = p2; } else { cpu.sr = s; cpu.a[7] += 6; cpu.pc = p2; } return; }
  if (op == 0x4E71) return;
  if ((op & 0xF0F8) == 0x50C8) {
    int dn = op & 7, cond = (op >> 8) & 0xF;
    int16_t disp = (int16_t)fetch16();
    if (!cond_true(cond)) {
      uint32_t v = (cpu.d[dn] - 1) & 0xFFFF;
      cpu.d[dn] = (cpu.d[dn] & 0xFFFF0000) | v;
      if (v != 0xFFFF) cpu.pc = (cpu.pc - 2) + disp;
    }
    return;
  }
  if ((op & 0xF0C0) == 0x50C0) {
    ea_t d = resolve_ea((op >> 3) & 7, op & 7, 1);
    write_ea(d, cond_true((op >> 8) & 0xF) ? 0xFF : 0);
    return;
  }
  if ((op & 0xFFF8) == 0x4880) {
    int r = op & 7;
    uint32_t v = (uint32_t)(int32_t)(int8_t)(cpu.d[r] & 0xFF);
    cpu.d[r] = (cpu.d[r] & 0xFFFF0000) | (v & 0xFFFF);
    set_f(86, 0); set_f(67, 0); set_nz(v & 0xFFFF, 2);
    return;
  }
  if ((op & 0xFFF8) == 0x48C0) {
    int r = op & 7;
    uint32_t v = (uint32_t)(int32_t)(int16_t)(cpu.d[r] & 0xFFFF);
    cpu.d[r] = v;
    set_f(86, 0); set_f(67, 0); set_nz(v, 4);
    return;
  }
  if (((op & 0xFF80) == 0x4880 || (op & 0xFF80) == 0x4C80) && ((op & 0x0038) != 0)) {
  int store = (op & 0x0400) == 0;
  int sz = (op & 0x0040) ? 4 : 2;
  int mode = (op >> 3) & 7, reg = op & 7;
  uint16_t mask = fetch16();
  int b, i2;
  if (store && mode == 3) { op_unimpl(op); return; }
  if (store && mode == 4) {
    int cnt = 0;
    uint32_t dd[8], aa[8];
    for (b = 0; b < 16; b++) if (mask & (1 << b)) cnt++;
    for (b = 0; b < 8; b++) { dd[b] = cpu.d[b]; aa[b] = cpu.a[b]; }
    cpu.a[reg] -= cnt * sz;
    { uint32_t na = cpu.a[reg]; int idx = 0;
      for (b = 15; b >= 0; b--) {
        int k;
        uint32_t v;
        if (!(mask & (1 << b))) continue;
        k = 15 - b;
        v = k < 8 ? dd[k] : aa[k - 8];
        if (sz == 2) mwrite16(na + (uint32_t)idx * 2, v);
        else mwrite32(na + (uint32_t)idx * 4, v);
        idx++;
      } }
  } else {
    ea_t e0 = resolve_ea(mode, reg, sz);
    uint32_t ad = e0.addr;
    for (b = 0; b < 16; b++) {
      if (!(mask & (1 << b))) continue;
      uint32_t v = sz == 2 ? mread16(ad) : mread32(ad);
      ad += sz;
      if (!store) {
        if (b < 8) cpu.d[b] = sz == 2 ? (cpu.d[b] & 0xFFFF0000) | v : v;
        else cpu.a[b - 8] = sz == 2 ? (uint32_t)(int32_t)(int16_t)v : v;
      } else {
        uint32_t w = b < 8 ? cpu.d[b] : cpu.a[b - 8];
        if (sz == 2) mwrite16(ad - sz, w); else mwrite32(ad - sz, w);
      }
    }
    if (!store && mode == 3) cpu.a[reg] = ad;
  }
  (void)i2;
  return;
}
  if ((op & 0xFF00) == 0x0000 || (op & 0xFF00) == 0x0200 || (op & 0xFF00) == 0x0400 || (op & 0xFF00) == 0x0600 || (op & 0xFF00) == 0x0A00 || (op & 0xFF00) == 0x0C00) {
    if (op == 0x003C || op == 0x023C || op == 0x0A3C) { uint32_t v = fetch16() & 0xFF; uint32_t c = cpu.sr & 0xFF;
      if (op == 0x003C) c |= v; else if (op == 0x023C) c &= v; else c ^= v;
      cpu.sr = (cpu.sr & 0xFF00) | c; return; }
    if (op == 0x007C || op == 0x027C || op == 0x0A7C) { uint32_t v = fetch16();
      { uint32_t nv; if (op == 0x007C) nv = cpu.sr | v; else if (op == 0x027C) nv = cpu.sr & v; else nv = cpu.sr ^ v; write_sr(nv); return; } }
    int f = (op >> 6) & 3;
    if (f == 3) { op_unimpl(op); return; }
    int sz = f == 0 ? 1 : f == 1 ? 2 : 4;
    uint32_t s = sz == 4 ? fetch32() : fetch16();
    ea_t d = resolve_ea((op >> 3) & 7, op & 7, sz);
    uint32_t v = read_ea(d), r;
    int hb = (op >> 8) & 0xF;
    if (hb == 0) alu_op(4, s, v, sz, &r);
    else if (hb == 2) alu_op(3, s, v, sz, &r);
    else if (hb == 4 || hb == 6) do_sub(0, 0, 1, &r);
    else if (hb == 10) alu_op(5, s, v, sz, &r);
    else if (hb == 12) { do_sub(v, s, sz, &r); return; }
    else { op_unimpl(op); return; }
    if (hb == 4) { uint32_t t; do_sub(v, s, sz, &t); write_ea(d, t); return; }
    if (hb == 6) { uint32_t t; do_add(v, s, sz, &t); write_ea(d, t); return; }
    write_ea(d, r);
    return;
  }
  if (((op & 0xFF00) == 0x4400 && (op & 0xFFC0) != 0x44C0) || ((op & 0xFF00) == 0x4600 && (op & 0xFFC0) != 0x46C0)) {
    int f = (op >> 6) & 3;
    if (f == 3) { op_unimpl(op); return; }
    int sz = f == 0 ? 1 : f == 1 ? 2 : 4;
    ea_t d = resolve_ea((op >> 3) & 7, op & 7, sz);
    uint32_t v = read_ea(d), r;
    if ((op & 0xFF00) == 0x4400) do_sub(0, v, sz, &r);
    else { uint32_t m = sz == 4 ? 0xFFFFFFFFu : sz == 2 ? 0xFFFFu : 0xFFu; r = (~v) & m; set_f(86,0); set_f(67,0); set_nz(r,sz); }
    write_ea(d, r);
    return;
  }
  if ((op & 0xF100) == 0x7000) {
    uint32_t v = (uint32_t)(int32_t)(int8_t)(op & 0xFF); cpu.d[(op >> 9) & 7] = v;
    set_f(86, 0); set_f(67, 0); set_nz(v, 4); return;
  }
  if ((op & 0xF1C0) == 0x80C0 || (op & 0xF1C0) == 0x81C0) {
    int rx = (op >> 9) & 7, isdivs = (op & 0x0100) != 0;
    ea_t s = resolve_ea((op >> 3) & 7, op & 7, 2);
    uint32_t dv = read_ea(s) & 0xFFFF;
    if (dv == 0) { snprintf(stop_msg, sizeof(stop_msg), "div0 %04x at %06x", op, (cpu.pc - 2) & 0xFFFFFF); stop_flag = 1; return; }
    if (!isdivs) {
      uint32_t dd = cpu.d[rx];
      uint32_t q = dd / dv, r = dd % dv;
      if (q > 0xFFFF) { set_f(86, 1); set_f(67, 0); }
      else { cpu.d[rx] = (r << 16) | q; set_f(86, 0); set_f(67, 0); set_nz(q & 0xFFFF, 2); }
    } else {
      int32_t dd = (int32_t)cpu.d[rx];
      int32_t dvs = (int32_t)(int16_t)dv;
      int32_t q = dd / dvs, r = dd % dvs;
      if (q > 32767 || q < -32768) { set_f(86, 1); set_f(67, 0); }
      else { cpu.d[rx] = (((uint32_t)(r & 0xFFFF) << 16) | ((uint32_t)(q & 0xFFFF))); set_f(86, 0); set_f(67, 0); set_nz((uint32_t)(q & 0xFFFF), 2); }
    }
    return;
  }
  if ((op & 0xF1C0) == 0xC0C0 || (op & 0xF1C0) == 0xC1C0) {
    int rx = (op >> 9) & 7, ismul = (op & 0x0100) != 0;
    ea_t s = resolve_ea((op >> 3) & 7, op & 7, 2);
    uint32_t v = read_ea(s) & 0xFFFF;
    uint32_t r;
    if (!ismul) { r = (cpu.d[rx] & 0xFFFF) * v; }
    else { r = (uint32_t)(((int32_t)(int16_t)(cpu.d[rx] & 0xFFFF)) * ((int32_t)(int16_t)v)); }
    cpu.d[rx] = r;
    set_f(86, 0); set_f(67, 0); set_nz(r, 4);
    return;
  }
  if ((op & 0xF000) == 0xC000 || (op & 0xF000) == 0x8000) {
    int om = (op >> 6) & 7, rx = (op >> 9) & 7, isand = (op & 0xF000) == 0xC000;
    int sz, r; uint32_t v;
    if (om & 4) { if (om == 6 || om == 7) { op_unimpl(op); return; } sz = om == 4 ? 2 : 4;
      ea_t d = resolve_ea((op >> 3) & 7, op & 7, sz); v = read_ea(d);
      if (isand) alu_op(3, cpu.d[rx], v, sz, (uint32_t*)&r); else alu_op(4, cpu.d[rx], v, sz, (uint32_t*)&r);
      write_ea(d, (uint32_t)r); return; }
    sz = om == 0 ? 1 : om == 1 ? 2 : 4;
    ea_t s = resolve_ea((op >> 3) & 7, op & 7, sz); v = read_ea(s);
    if (isand) alu_op(3, cpu.d[rx], v, sz, (uint32_t*)&r); else alu_op(4, cpu.d[rx], v, sz, (uint32_t*)&r);
    if (sz == 4) cpu.d[rx] = (uint32_t)r; else if (sz == 2) cpu.d[rx] = (cpu.d[rx] & 0xFFFF0000) | (uint32_t)r; else cpu.d[rx] = (cpu.d[rx] & 0xFFFFFF00) | (uint32_t)r;
    return;
  }
  if ((op & 0xF100) == 0xB100) {
    int f = (op >> 6) & 3; if (f == 3) { op_unimpl(op); return; }
    int sz = f == 0 ? 1 : f == 1 ? 2 : 4, rx = (op >> 9) & 7, r; uint32_t v;
    ea_t d = resolve_ea((op >> 3) & 7, op & 7, sz); v = read_ea(d);
    alu_op(5, cpu.d[rx], v, sz, (uint32_t*)&r); write_ea(d, (uint32_t)r); return;
  }
  snprintf(stop_msg, sizeof(stop_msg), "unimplemented %04x at %06x", op, (cpu.pc - 2) & 0xFFFFFF);
  stop_flag = 1;
}
