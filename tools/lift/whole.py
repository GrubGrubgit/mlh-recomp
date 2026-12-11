"""whole.py v1: closure-based honest survey + dispatch seeding for whole-function lift.

Coverage unit = per-fn CONTROL-FLOW CLOSURE over walk's code dict:
  worklist=[fn]; follow bcc/jsr/dbra targets + linear flow; follow bra/jmp-label
  targets in-range (no linear continuation past them); jmp-pc-idx pushes its
  ROM-table entries; rts/rte/rtr/trapv/illegal end paths; jsr-indirect continues
  linear; jmp-indirect ends path.
Code in a fn's range NOT in its closure (dead islands, cov noise, tables) is
TRIAGE (reported, dispositioned) - not a blocker. Unreachable code can't fail.

L1-gate safe: all seeds live here; traverse.py untouched.
"""
import sys
import re
sys.path.insert(0, "mlh-disasm/tools")
import traverse
import disasm
import capstone as cs

rom = open(traverse.ROM_PATH, "rb").read()
names = traverse.load_names()
# v25_vectors_20261206: unclaimed live code (no mightyweenie label,
# unreachable from any head). Real entries so the headless pump (and dispatch)
# can invoke them like any function.
#   0x13F96 = level-6 (VBLANK) handler: saves regs, walks the A5 callback chain
#             (*(a5+6) indirect calls), pad/timer work. L2 (0x14012) and L4
#             (0x14142) vectors are bare `rte` - nothing to lift or invoke.
#   0x13FD2 = trampoline into rink_oscillator: cov-hockey hit x1, no static
#             caller (reached via callback chain or init path).
# v26_reset_20261206: 0x200 = cold-boot reset (TMSS/VDP/Z80/RAM init, enters
# game). Fault/trap clusters skipped deliberately (0x6b8 stop/rte handlers,
# 0x14144+ trap stubs; real faults surface via lift_trap).
VECTOR_ENTRIES = {0x13F96: 'vblank_handler', 0x13FD2: 'vblank_sub_13fd2', 0x200: 'reset'}
names.update(VECTOR_ENTRIES)
# v28_faultcont_20261206: 0x20DE = continuation of F_20C0_boot_init past the
# $FFFF word at 0x20DC (Line-F; vector 11 at 0x14146 is a bare rte, so on
# hardware it faults and resumes at 0x20DE as a 2-byte nop). The walker stops
# at $FFFF, truncating the F_20C0 true body (jsr chain incl the 0x148F0 vblank
# registrar); seeding 0x20DE lets the island fixpoint pick up the tail.
names[0x20DE] = 'island_20de'
# v32_picstubs_20261206: lea-imm/jsr-(An) picture-codec callbacks, unreachable 
# except via register-indirect (F_15a70 dispatches A2=0x15a5c/0x15a6a; 0x14602 jmps 
# A0=0x15ab8/0x15abe). The silent dispatch default dropped all their E526/E626 
# pixel writes (PROVEN by DISPATCH-MISS probe: 15a6a x20 + 15abe x2 over 9 frames; 
# 15a5c/15ab8 are the same-class free-path twins, needed when title_free runs).
names[0x15A5C] = 'island_15a5c'
names[0x15A6A] = 'island_15a6a'
names[0x15AB8] = 'island_15ab8'
names[0x15ABE] = 'island_15abe'
# v16_btnidx_20261212: jsr (a1,d0) at 0x1AB8 with a1=$1B24 (F_19b8 button-action
# computed jump). Lifted as pointer-table dispatch; HW is base+offset (PC =
# 0x1B24+D0). D0 from 1BC1E words via ctx tables (D0=0 recursion + tap/hold
# entries; verified live: tap-B->0xE8, hold-B->0x96). 0x1B38 excluded (mid-insn).
names[0x1B3C] = 'island_1b3c'
names[0x1B8A] = 'island_1b8a'
names[0x1BA2] = 'island_1ba2'
names[0x1C0C] = 'island_1c0c'
names[0x1C26] = 'island_1c26'
names[0x1C34] = 'island_1c34'
names[0x1C4E] = 'island_1c4e'
names[0x1C5A] = 'island_1c5a'
names[0x1C78] = 'island_1c78'
names[0x1D0A] = 'island_1d0a'
# v33_inlinedata_20261206: ROM 0x20C6 jsr $141a8 is followed by inline DATA
# (VDP reg table 0x20CC..0x20DB + $FFFF terminator at 0x20DC), not code.
# F_141a8 opens with movea.l (a7)+,a0: pops the jsr return address (= table
# base), F_1419e walks the table to $FFFF, then jmp (a0) lands on the resume
# addr (0x20DE, a v28 entry). PROVEN by capstone of 0x20B0.. (jsr/table/ffff/
# jsr-13fd2): lift ran table bytes as or.b/sbcd code AND F_141a8 walked 211
# garbage VDP words (probe4182 log), so every CA shadow was wrong (CA65 1f vs
# 04, CA67 6e vs 64, CA71+ nonzero vs 0, CA7D 00 vs 81). Survey: only two
# entry-poppers exist (0x141A8, 0xADC2); 0xADC2 is bcc/jmp-reached (stack
# args, no return pushed) so only 0x141A8 needs the push+skip treatment.
# (Corrects the v28 note: no fault/resume involved, the $FFFF is the table
# terminator the reader stops at.)
INLINE_DATA_FNS = {0x141A8}
LAB = sorted([a for a in names if a >= 0x200])
ENDOF = {a: LAB[i + 1] for i, a in enumerate(LAB[:-1])}
LAST_END = len(rom)


def base_seeds():
    seeds = set(LAB)
    for i in range(0, 0x100, 4):
        v = int.from_bytes(rom[i:i + 4], "big")
        if v % 2 == 0 and 0x200 <= v < len(rom):
            seeds.add(v)
    seeds.update(traverse.DATA_RANGES_RESUME)
    for cov in ["scratch/cov-hockey.txt", "scratch/cov-play.txt"]:
        try:
            f = open(cov)
        except OSError:
            continue
        for ln in f:
            s = ln.strip().split()
            if len(s) == 2:
                try:
                    a = int(s[0], 16)
                except ValueError:
                    continue
                if 0x200 <= a < len(rom):
                    seeds.add(a)
    return seeds


MD = cs.Cs(cs.CS_ARCH_M68K, cs.CS_MODE_BIG_ENDIAN)


def sweep(fn, end):
    out = {}
    for ins in MD.disasm(rom[fn:end], fn):
        if ins.address >= end:
            break
        out[ins.address] = ins
    return out


TABLE_SITES = [
    (0x16f28, 0x16f28, 0x16faa, None),
    (0x16fb4, 0x16fb4, 0x17036, None),
    (0x17040, 0x17040, 0x170c0, None),
    (0x170c6, 0x170c6, 0x17158, None),
    (0x1715e, 0x1715e, 0x17296, 0x17296 + 256),  # channels_tick: 128 states
    (0x178aa, 0x178c6, 0x178d8, 0x178f0),
]

EXTRA_SEEDS = [0x14a6a, 0x159b6, 0x1432c, 0x14334, 0x1095e]


# v11_pea_20261210: pea+rts computed jumps.
PEA_BASES = [0x1D90,0x929E,0xA6DE,0xAC30,0xC93C,0xCA22,0xD996,0xE32E,0xE51E,0xF640,0xFC84,0xFCD2,0xFD5E,0xFDE2,0xFE9C,0xFFFA,0x100E0,0x1021E,0x1122A,0xC958]
def pea_entries():
    ent = {}
    for b in PEA_BASES:
        tgts = []
        for i in range(32):
            v = int.from_bytes(rom[b+i*4:b+i*4+4], "big")
            if v % 2 == 0 and 0x200 <= v < len(rom):
                tgts.append(v)
            else:
                break
        assert tgts, "pea table empty"
        ent[b] = tgts
    return ent
def pea_seeds(entries=None):
    entries = entries if entries is not None else pea_entries()
    out = set()
    for v in entries.values():
        out.update(v)
    return out
  # v24_cascade_20261206: 0x14330 is mid-cascade, not an arm

# jmp-pc-idx entries per site base: table hits computed in dispatch_entries();
# non-table sites explicit here (fade bra-table run, Duff span, skip pads).
EXTRA_ENTRIES = {
    0x14a6a: [0x14a6a + 2 * k for k in range(8)],
}


def inline_resume(site, size, cap=256):
    a = site + size
    while cap > 0:
        cap -= 1
        if a + 1 >= len(rom):
            return None
        if rom[a] == 255 and rom[a+1] == 255:
            return a + 2
        a += 2
    return None

def dispatch_entries():
    """{site_base: [entry addrs]} for every jmp $BASE(pc,dN) site."""
    ent = dict(EXTRA_ENTRIES)
    for fn, base, ts, te in TABLE_SITES:
        if te is None:
            te = ENDOF[fn]
        S = sweep(fn, ENDOF[fn])
        hits = set()
        for off in range(0, te - ts, 2):
            w = int.from_bytes(rom[ts + off:ts + off + 2], "big")
            if w & 0x8000:
                w -= 0x10000
            if base + w in S:
                hits.add(base + w)
        ent[base] = sorted(hits)
    _DUFF = {0x159b6: 16, 0x1432c: 8}  # v36_duff16_20261206: ROM stride-8 arm counts per capstone dump
    for _b, _n in _DUFF.items():
        ent[_b] = [_b + 8 * k for k in range(_n)]
    return ent


def dispatch_seeds(entries):
    seeds = set(EXTRA_SEEDS)
    for v in entries.values():
        seeds.update(v)
    return seeds


def lift_rx():
    LSRC = open("mlh-recomp/tools/lift/lift.py").read()
    LP = []
    q = chr(39)
    for m in re.finditer("re.match" + chr(92) + chr(40) + "r" + q, LSRC):
        st = m.end()
        en = LSRC.find(q + ", op)", st)
        if en > st:
            if chr(10) in LSRC[st:en]:
                continue
            LP.append(LSRC[st:en])
    RX = [re.compile(p) for p in LP]
    RX.append(re.compile("rts$"))
    RX.append(re.compile("nop$"))
    return RX


def optext(a, ins):
    mnem, os = disasm.norm(ins.mnemonic, ins.op_str)
    os = traverse.pctext(a, ins.size, bytes(ins.bytes), os, ins.mnemonic)
    return ("%s %s" % (mnem, os)).strip()


def jmp_base(op):
    m = re.match(r"jmp\s+\$([0-9a-fA-F]+)\(pc,d[0-7]\)$", op)
    if m:
        return int(m.group(1), 16) & 0xFFFFFF
    return None


def abs_target(op):
    # mirror emit.ctl_target: absolutes may carry .b/.w/.l or (pc) suffixes
    # (capstone d16(PC) prints the true absolute target).
    m = re.search(r"\$([0-9a-fA-F]+)(?:\.[bwl])?(?:\(pc\))?$", op)
    if m:
        return int(m.group(1), 16)
    return None


def closure(fn, end, code, entries):
    """Returns (visited_addrs_in_order, misses=[(addr, op)])."""
    seen = set()
    work = [fn]
    order = []
    misses = []
    RX = closure.RX
    while work:
        cur = work.pop()
        if cur in seen or cur not in code or cur < fn or cur >= end:
            continue
        seen.add(cur)
        order.append(cur)
        ins = code[cur]
        op = optext(cur, ins)
        mn = ins.mnemonic.split(".")[0]
        raw = ins.mnemonic + " " + ins.op_str
        if mn in ("rts", "rte", "rtr", "trapv", "illegal"):
            continue  # path-end: never a miss (lift.py emits return/trap)
        if not any(rx.match(op) for rx in RX):
            misses.append((cur, op))
        if mn == "jmp" and "(a" in raw and "(pc" not in raw:
            continue  # jmp (aN): indirect tail, target unknown
        b = jmp_base(op)
        if b is not None:
            for e in entries.get(b, []):
                work.append(e)
            continue  # no linear continuation past computed jump
        if mn in ("bra", "jmp"):
            t = abs_target(op)
            if t is not None and fn <= t < end:
                work.append(t)
            continue  # no linear continuation past bra/tail-jump
        if mn in ("bsr", "jsr") or mn in traverse.BRANCH or mn.startswith("db"):
            t = traverse.follow_target(ins, cur)
            if t is None:
                t = abs_target(op)
            if t is not None and fn <= t < end:
                work.append(t)
            if mn in ("bsr", "jsr") and t in INLINE_DATA_FNS:
                continue  # inline-data reader consumes fall-through bytes as data; resume reached at runtime via its jmp (a0)
            nxt = cur + ins.size
            work.append(nxt)
            continue
        work.append(cur + ins.size)
    return order, misses


closure.RX = None


def main():
    closure.RX = lift_rx()
    entries = dispatch_entries()
    for b in sorted(entries):
        print("entries %x: %s" %
              (b, " ".join("%x" % e for e in entries[b])))
    entries_pea = pea_entries()
    seeds = base_seeds() | dispatch_seeds(entries) | pea_seeds(entries_pea)
    print("SEEDS:", len(seeds))
    code = traverse.walk(rom, seeds)
    print("CODE_INSNS:", len(code))
    from collections import Counter
    miss = Counter()
    badfns = {}
    visited_all = set()
    for i, a in enumerate(LAB):
        end = LAB[i + 1] if i + 1 < len(LAB) else LAST_END
        order, misses = closure(a, end, code, entries)
        visited_all.update(order)
        for c, op in misses:
            miss[op[:70]] += 1
        if misses:
            badfns[a] = misses[0]
    print("LABELED_FNS:", len(LAB), "LIFTABLE:", len(LAB) - len(badfns),
          "/", len(LAB))
    print("UNLIFTABLE_FNS:", len(badfns))
    for a in sorted(badfns):
        print("  %x %s BLOCK %s // %s" %
              (a, names[a], badfns[a][1][:60], hex(badfns[a][0])))
    if len(sys.argv) > 1 and sys.argv[1] == "verbose":
        for i, a in enumerate(LAB):
            end = LAB[i + 1] if i + 1 < len(LAB) else LAST_END
            order, misses = closure(a, end, code, entries)
            if misses:
                print("FN %x %s misses=%d" % (a, names[a], len(misses)))
                for c, op in misses:
                    print("    %x %s" % (c, op))
    print("top blocking patterns:")
    for k, v in miss.most_common(15):
        print("  ", v, k)
    tri = sorted([c for c in code if c >= LAB[0] and c not in visited_all])
    print("TRIAGE (in-code, in-range, unreachable):", len(tri))
    print("  sample:", " ".join("%x" % c for c in tri[:30]))


if __name__ == "__main__":
    main()
