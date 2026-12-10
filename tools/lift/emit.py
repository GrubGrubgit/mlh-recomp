"""emit.py: whole-function C emission driver.

Reads closures from whole.py, writes:
  gen/mega_snip.s  - one entry per labeled fn (#ENTRY + F_ head), L_ labels on
                     absolute branch targets + dispatch entries only
  gen/names.csv    - every entry head + absolute target addr -> label
  gen/dispatch.csv - jmp-pc-idx local-switch rows (base,offset,target label)

Fail-stop checks (loud, before emit):
  C1 every absolute target in closures is decoded code (in walk dict)
  C2 every absolute jsr target is an entry head (else L_() call breaks C)
  C3 every cross-range jmp/bra/bcc/dbra target is an entry head

C2/C3 misses become island entries (fixpoint loop): the target address gets a
synthetic name (island_<addr>) and is added to LAB, so its closure is emitted
as its own C function and the branch becomes a call. Islands duplicate the
host range tail (each entry is self-contained); entry heads take exactly one
names.csv row (their F_ name) so lift.py resolves calls correctly.
"""
import sys
import os
import re
sys.path.insert(0, "mlh-disasm/tools")
sys.path.insert(0, "mlh-recomp/tools/lift")
import traverse
import whole

OUTD = "mlh-recomp/gen"


def ctl_target(op, ins):
    """Absolute control-flow target addr, or None (immediates/indirect/computed)."""
    raw = ins.mnemonic + " " + ins.op_str
    if whole.jmp_base(op) is not None:
        return None
    if "(a" in raw and "(pc" not in raw:
        return None
    mn = ins.mnemonic.split(".")[0]
    if mn not in ("jmp", "bra", "bsr", "jsr") and mn not in traverse.BRANCH \
            and not mn.startswith("db"):
        return None
    # absolute addrs may carry a size suffix (jsr $4c84.l) or (pc)
    # (d16(PC) pre-resolved absolute by pctext); index/indirect already excluded.
    m = re.search(r"\$([0-9a-fA-F]+)(?:\.[bwl])?(?:\(pc\))?$", op)
    if not m:
        return None
    return int(m.group(1), 16)


def collect_islands(fns, code, entry_heads):
    """Absolute targets that need their own entry: jsr/bsr to non-heads and
    cross-range jmp/bra/bcc/dbra to non-heads. Returns set of addrs."""
    out = set()
    for a, end, order in fns:
        for c in order:
            op = whole.optext(c, code[c])
            ins = code[c]
            mn = ins.mnemonic.split(".")[0]
            raw = ins.mnemonic + " " + ins.op_str
            if "(a" in raw and "(pc" not in raw:
                continue  # register-indirect: runtime dispatch
            if whole.jmp_base(op) is not None:
                continue  # computed: local switch via dispatch.csv
            t = ctl_target(op, ins)
            if t is None:
                continue
            same_range = a <= t < end
            if mn in ("jsr", "bsr"):
                if t not in entry_heads:
                    out.add(t)
            elif mn in ("jmp", "bra") or mn in traverse.BRANCH or mn.startswith("db"):
                if not same_range and t not in entry_heads:
                    out.add(t)
    return out


def main():
    whole.closure.RX = whole.lift_rx()
    entries = whole.dispatch_entries()
    entries_pea = whole.pea_entries()
    seeds = whole.base_seeds() | whole.dispatch_seeds(entries) | whole.pea_seeds(entries_pea)
    code = traverse.walk(whole.rom, seeds)
    print("CODE_INSNS:", len(code))
    names = dict(whole.names)
    LAB = sorted(whole.LAB)
    for v in sorted(whole.pea_seeds(entries_pea)):
        if v not in names:
            names[v] = "pea_%x" % v
    LAB = sorted(set(LAB) | set(whole.pea_seeds(entries_pea)))
    print("PEA targets:", len(whole.pea_seeds(entries_pea)))

    fns = None
    for _round in range(10):
        fns = []
        for i, a in enumerate(LAB):
            end = LAB[i + 1] if i + 1 < len(LAB) else whole.LAST_END
            order, misses = whole.closure(a, end, code, entries)
            if misses:
                print("MISS %x %s:" % (a, names.get(a, "?")))
                for c, op in misses:
                    print("   %x %s" % (c, op))
                sys.exit(1)
            fns.append((a, end, sorted(order)))

        # C1: every absolute target in closures must be decoded code
        bad = []
        for a, end, order in fns:
            for c in order:
                op = whole.optext(c, code[c])
                t = ctl_target(op, code[c])
                if t is not None and t not in code:
                    bad.append((c, op, t))
        if bad:
            print("C1 FAIL: absolute target not decoded code:")
            for c, op, t in bad[:20]:
                print("   %x %s -> %x" % (c, op, t))
            sys.exit(1)

        entry_heads = set(LAB)
        isl = collect_islands(fns, code, entry_heads)
        isl = {t for t in isl if t in code}
        if not isl:
            break
        for t in sorted(isl):
            if t not in names:
                names[t] = "island_%x" % t
        LAB = sorted(set(LAB) | isl)
        print("round %d: +%d islands" % (_round, len(isl)))
    else:
        print("ISLAND FIXPOINT FAILED")
        sys.exit(1)

    entry_heads = set(LAB)

    def is_entry(t):
        return t in entry_heads

    # label assignment: F_ heads + L_ for absolute in-closure targets (non-heads) + entries
    need_L = set()
    for a, end, order in fns:
        for c in order:
            op = whole.optext(c, code[c])
            t = ctl_target(op, code[c])
            if t is not None and t != a and a <= t < end and t not in entry_heads:
                need_L.add(t)
    for v in entries.values():
        need_L.update(v)
    need_L -= entry_heads

    def fname(a):
        return "F_%x_%s" % (a, re.sub(r"[^A-Za-z0-9_]", "_", names[a]))

    os.makedirs(OUTD, exist_ok=True)
    snip = []
    name_rows = ["address,name"]
    disp_rows = ["base,offset,target"]
    for a, end, order in fns:
        snip.append("# ENTRY")
        snip.append(fname(a) + ":")
        name_rows.append("%x,%s" % (a, fname(a)))
        lset = set([c for c in order if c in need_L])
        for c in order:
            if c in lset:
                lab = "L_%x" % c
                snip.append(lab + ":")
                name_rows.append("%x,%s" % (c, lab))
            _op = whole.optext(c, code[c])
            _ins = code[c]
            _inl = _ins.mnemonic.split(".")[0] in ("jsr", "bsr") and ctl_target(_op, _ins) in whole.INLINE_DATA_FNS
            if _inl:
                snip.append("  pea.l $%x.l" % (c + _ins.size))  # v33_inlinedata_20261206: push inline-table base for (a7)+ popper
            snip.append("  " + _op)
            if _inl:
                snip.append("  rts")  # v33: site never regains control (reader jumps to resume); return suppresses v24 fall-through call (dead after return)
    for b in sorted(entries):
        for e in sorted(entries[b]):
            tgt = fname(e) if e in entry_heads else "L_%x" % e
            disp_rows.append("%x,%x,%s" % (b, e - b, tgt))
    open(OUTD + "/mega_snip.s", "w").write("\n".join(snip) + "\n")
    open(OUTD + "/names.csv", "w").write("\n".join(name_rows) + "\n")
    open(OUTD + "/dispatch.csv", "w").write("\n".join(disp_rows) + "\n")
    print("entries:", len(fns), "snip ops:", sum(len(o) for _, _, o in fns),
          "labels:", len(name_rows) - 1)
    print("EMIT OK")


if __name__ == "__main__":
    main()
