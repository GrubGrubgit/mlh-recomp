import sys
def load_regs(p):
    t = open(p).read().strip().split()
    return [int(x, 16) for x in t]
def cmp_pair(tag, i):
    base = "scratch/parity/%s_%d" % (tag, i)
    try:
        entry = load_regs(base + "_entry.regs")
        exitr = load_regs(base + "_exit.regs")
        lift = load_regs(base + "_lift.regs")
    except Exception as ex:
        print("PAIR%s-%d SKIP" % (tag, i), ex)
        return None
    ok = True
    notes = []
    if lift[0:8] != exitr[0:8]:
        ok = False
        notes.append("D mismatch")
        print(tag, i, "D-ORACLE", [hex(x) for x in exitr[0:8]])
        print(tag, i, "D-LIFT", [hex(x) for x in lift[0:8]])
    if [v & 16777215 for v in lift[8:15]] != [v & 16777215 for v in exitr[8:15]]:  # 68000 = 24-bit bus, top byte don't-care
        ok = False
        notes.append("A0-A6 mismatch")
    if lift[15] != entry[15]:
        ok = False
        notes.append("A7 lift moved")
    if (exitr[15] & 16777215) != ((entry[15] + 4) & 16777215):
        ok = False
        notes.append("A7 exit not entry+4")
    if (entry[16] & 65280) != (exitr[16] & 65280) or (entry[16] & 65280) != (lift[16] & 65280):
        ok = False
        notes.append("SR sysbyte mismatch")
    print("%s-%d SR entry=%04x exit=%04x lift=%04x" % (tag, i, entry[16] & 65535, exitr[16] & 65535, lift[16] & 65535))
    try:
        lr = open(base + "_lift.ram", "rb").read()
        xr = open(base + "_exit.ram", "rb").read()
    except Exception as ex:
        print("%s-%d RAM SKIP" % (tag, i), ex)
        return None
    esp = entry[15] & 16777215
    xsp = exitr[15] & 16777215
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
        print(tag, i, "RAM diff count", len(diffs), "first", [hex(16711680 + d) for d in diffs[0:10]])
    else:
        print("%s-%d RAM match outside stack window" % (tag, i))
    print("%s-%d" % (tag, i), "PASS" if ok else "FAIL", " ".join(notes))
    return ok
tag = sys.argv[1] if len(sys.argv) > 1 else "01425e"
count = int(sys.argv[2]) if len(sys.argv) > 2 else 4
results = []
for i in range(count):
    results.append(cmp_pair(tag, i))
print("SUMMARY", tag, results)
