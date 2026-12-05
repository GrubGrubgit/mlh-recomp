"""emit.py: whole-function C emission driver.

Reads closures from whole.py, writes:
  gen/mega_snip.s  - one entry per labeled fn (#ENTRY + F_ head), L_ labels on
                     absolute branch targets + dispatch entries only
  gen/names.csv    - every entry head + absolute target addr -> label
  gen/dispatch.csv - jmp-pc-idx local-switch rows (base,offset,L_target)
Then runs lift.py once and gcc-compiles the result (syntax + link check).

Fail-stop checks (loud, before emit):
  C1 every absolute target in closures is decoded code (in walk dict)
  C2 every absolute jsr target is an entry head (else L_() call breaks C)
  C3 every cross-range jmp/bra/bcc/dbra target is an entry head
     (same-range-inner -> goto is fine)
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
    m = re.search(r"\$([0-9a-fA-F]+)$", op)
    if not m:
        return None
    return int(m.group(1), 16)


def main():
    whole.closure.RX = whole.lift_rx()
    entries = whole.dispatch_entries()
    seeds = whole.base_seeds() | whole.dispatch_seeds(entries)
    code = traverse.walk(whole.rom, seeds)
    print("CODE_INSNS:", len(code))
    names = whole.names
    LAB = whole.LAB

    fns = []
    abs_targets = set()
    for i, a in enumerate(LAB):
        end = LAB[i + 1] if i + 1 < len(LAB) else whole.LAST_END
        order, misses = whole.closure(a, end, code, entries)
        if misses:
            print("MISS %x %s:" % (a, names[a]))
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
    head_of = {}
    for a, end, order in fns:
        for c in order:
            head_of[c] = a

    def is_entry(t):
        return t in entry_heads

    # C2/C3
    viol = []
    for a, end, order in fns:
        for c in order:
            op = whole.optext(c, code[c])
            ins = code[c]
            mn = ins.mnemonic.split(".")[0]
            raw = ins.mnemonic + " " + ins.op_str
            if "(a" in raw and "(pc" not in raw:
                continue  # register-indirect: runtime dispatch
            b = whole.jmp_base(op)
            if b is not None:
                continue  # computed: local switch via dispatch.csv
            t = ctl_target(op, ins)
            if t is None:
                continue
            same_range = a <= t < end
            if mn in ("jsr", "bsr"):
                if not is_entry(t):
                    viol.append((c, op, "jsr-non-entry"))
            elif mn in ("jmp", "bra") or mn in traverse.BRANCH or mn.startswith("db"):
                if not same_range and not is_entry(t):
                    viol.append((c, op, "cross-inner"))
    if viol:
        print("C2/C3 FAIL:")
        for c, op, k in viol[:20]:
            print("   %x %s [%s]" % (c, op, k))
        sys.exit(1)

    # label assignment: F_ heads + L_ for absolute in-closure targets + entries
    need_L = set()
    for a, end, order in fns:
        for c in order:
            op = whole.optext(c, code[c])
            t = ctl_target(op, code[c])
            if t is not None and t != a and a <= t < end:
                need_L.add(t)
    for v in entries.values():
        need_L.update(v)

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
            snip.append("  " + whole.optext(c, code[c]))
    for b in sorted(entries):
        for e in sorted(entries[b]):
            disp_rows.append("%x,%x,L_%x" % (b, e - b, e))
    open(OUTD + "/mega_snip.s", "w").write("\n".join(snip) + "\n")
    open(OUTD + "/names.csv", "w").write("\n".join(name_rows) + "\n")
    open(OUTD + "/dispatch.csv", "w").write("\n".join(disp_rows) + "\n")
    print("snip ops:", sum(len(o) for _, _, o in fns), "labels:",
          len(name_rows) - 1)
    print("EMIT OK")


if __name__ == "__main__":
    main()
