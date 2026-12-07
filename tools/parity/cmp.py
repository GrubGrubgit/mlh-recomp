import sys
def load_regs(p):
    t = open(p).read().strip().split()
    return [int(x, 16) for x in t]
def cmp_pair(tag, entry_p, exit_p, lift_p, liftram_p, exitram_p):
    entry = load_regs(entry_p)
    exitr = load_regs(exit_p)
    lift = load_regs(lift_p)
    ok = True
    notes = []
    ed = entry[0:8]
    xd = exitr[0:8]
    ld = lift[0:8]
    ea = entry[8:16]
    xa = exitr[8:16]
    la = lift[8:16]
    if ld != xd:
        ok = False
        notes.append("D mismatch")
        print(tag, "D-ORACLE", [hex(x) for x in xd])
        print(tag, "D-LIFT", [hex(x) for x in ld])
    if la[0:7] != xa[0:7]:
        ok = False
        notes.append("A0-A6 mismatch")
    if la[7] != ea[7]:
        ok = False
        notes.append("A7 lift moved")
    if (xa[7] & 16777215) != ((ea[7] + 4) & 16777215):
        ok = False
        notes.append("A7 exit not entry+4")
    esys = entry[16] & 65280
    xsys = exitr[16] & 65280
    lsys = lift[16] & 65280
    if not (esys == xsys == lsys):
        ok = False
        notes.append("SR sysbyte mismatch")
    eccr = entry[16] & 255
    xccr = exitr[16] & 255
    lccr = lift[16] & 255
    print(tag, "SR entry=%04x exit=%04x lift=%04x" % (entry[16] & 65535, exitr[16] & 65535, lift[16] & 65535))
    lr = open(liftram_p, "rb").read()
    xr = open(exitram_p, "rb").read()
    er = open(entry_p.replace("_entry.regs", "_entry.ram"), "rb").read()
    esp = ea[7] & 16777215
    xsp = xa[7] & 16777215
    lo = esp - 2048
    if lo < 16711680:
        lo = 16711680
    diffs = []
    for off in range(len(lr)):
        if lr[off] != xr[off]:
            addr = 16711680 + off
            if lo <= addr < xsp:
                continue
            diffs.append(off)
    if diffs:
        ok = False
        notes.append("RAM diffs outside stack window")
        print(tag, "RAM diff count", len(diffs), "first", [hex(16711680 + d) for d in diffs[0:10]])
    else:
        print(tag, "RAM match outside stack window")
    print(tag, "PASS" if ok else "FAIL", " ".join(notes))
    return ok
base = "scratch/parity1/01427c"
results = []
for i in [0, 1, 2, 3]:
    e = "%s_%d_entry.regs" % (base, i)
    x = "%s_%d_exit.regs" % (base, i)
    l = "scratch/parity/01427c_%d_lift.regs" % i
    lm = "scratch/parity/01427c_%d_lift.ram" % i
    xm = "%s_%d_exit.ram" % (base, i)
    try:
        results.append(cmp_pair("PAIR%d" % i, e, x, l, lm, xm))
    except Exception as ex:
        print("PAIR%d ERROR" % i, ex)
        results.append(False)
print("SUMMARY", results)
