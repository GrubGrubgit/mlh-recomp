import socket, sys, os
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 1238
TARGET = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x1425e
PAIRS = int(sys.argv[3]) if len(sys.argv) > 3 else 4
OUTDIR = sys.argv[4] if len(sys.argv) > 4 else "scratch/parity"
ALLOWPATH = sys.argv[5] if len(sys.argv) > 5 else ""
ALLOW = set()
if ALLOWPATH:
    import re as _re
    for _ln in open(ALLOWPATH):
        _m = _re.match(r"\s*([0-9a-fA-F]+)", _ln)
        if _m:
            ALLOW.add(int(_m.group(1), 16) & 16777215)
def cksum(b):
    return sum(b) & 255
def send_recv(s, f, payload):
    pkt = b"$" + payload + b"#" + ("%02x" % cksum(payload)).encode()
    s.sendall(pkt)
    while True:
        ch = f.read(1)
        if not ch:
            raise RuntimeError("eof")
        if ch == b"+":
            continue
        if ch == b"$":
            break
        if ch == b"-":
            s.sendall(pkt)
            continue
    data = b""
    while True:
        ch = f.read(1)
        if ch == b"#":
            break
        data += ch
    f.read(2)
    s.sendall(b"+")
    return data
def get_regs(s, f):
    g = send_recv(s, f, b"g")
    return [g[i:i+8].decode() for i in range(0, (len(g) // 8) * 8, 8)]
def read_mem(s, f, addr, ln):
    out = b""
    tries = 0
    while len(out) < ln and tries < 3:
        a = addr + len(out)
        rem = ln - len(out)
        try:
            while rem > 0:
                n = rem
                if n > 512:
                    n = 512
                chunk = bytes.fromhex(send_recv(s, f, ("m%x,%x" % (a, n)).encode()).decode())
                if not chunk:
                    break
                out += chunk
                a += len(chunk)
                rem -= len(chunk)
        except Exception as ex:
            print("read err", ex, flush=True)
        if len(out) < ln:
            tries += 1
            print("retry ram", len(out), flush=True)
    return out
os.makedirs(OUTDIR, exist_ok=True)
tag = "%06x" % TARGET
s = socket.create_connection(("127.0.0.1", PORT), timeout=30)
s.settimeout(600)
f = s.makefile("rb")
print("halt:", send_recv(s, f, b"?"), flush=True)
print("set entry:", send_recv(s, f, ("Z0,%x,4" % TARGET).encode()), flush=True)
n = 0
stray = 0
while n < PAIRS and stray < 200:
    stop = send_recv(s, f, b"c")
    print("stop:", stop.decode(errors="replace")[:64], flush=True)
    w = get_regs(s, f)
    pc = int(w[17], 16)
    if pc != TARGET:
        stray += 1
        print("stray pc=%06x" % pc, flush=True)
        continue
    sp = int(w[15], 16)
    retb = read_mem(s, f, sp & 16777215, 4)
    if len(retb) != 4:
        print("bad ret read", flush=True)
        stray += 1
        continue
    ret = int.from_bytes(retb, "big") & 16777215
    er = open("%s/%s_%d_entry.regs" % (OUTDIR, tag, n), "w")
    er.write(" ".join(w) + chr(10))
    er.close()
    ed = read_mem(s, f, 16711680, 65536)
    if len(ed) != 65536:
        print("bad entry ram", len(ed), flush=True)
        stray += 1
        continue
    open("%s/%s_%d_entry.ram" % (OUTDIR, tag, n), "wb").write(ed)
    try:
        pdb = read_mem(s, f, 12582912, 16)
        if len(pdb) == 16:
            open("%s/%s_%d_ports.bin" % (OUTDIR, tag, n), "wb").write(pdb)
    except Exception as ex:
        print("ports skip", ex, flush=True)
    if ALLOW and ret not in ALLOW:
        print("RET-UNLISTED pc=%06x (accepting, flagged)" % ret, flush=True)
    print("pair %s #%d entry ret=%06x" % (tag, n, ret), flush=True)
    print("drop entry bp:", send_recv(s, f, ("z0,%x,4" % TARGET).encode()), flush=True)
    print("set ret:", send_recv(s, f, ("Z0,%x,4" % ret).encode()), flush=True)
    while True:
        stop2 = send_recv(s, f, b"c")
        print("stop:", stop2.decode(errors="replace")[:64], flush=True)
        w2 = get_regs(s, f)
        pc2 = int(w2[17], 16)
        if pc2 != ret:
            print("ret stray pc=%06x want=%06x (keeping ret bp)" % (pc2, ret), flush=True)
            stray += 1
            if stray >= 200:
                break
            continue
        er2 = open("%s/%s_%d_exit.regs" % (OUTDIR, tag, n), "w")
        er2.write(" ".join(w2) + chr(10))
        er2.close()
        xd = read_mem(s, f, 16711680, 65536)
        if len(xd) != 65536:
            print("bad exit ram", flush=True)
            send_recv(s, f, ("z0,%x,4" % ret).encode())
            send_recv(s, f, ("Z0,%x,4" % TARGET).encode())
            stray += 1
            break
        open("%s/%s_%d_exit.ram" % (OUTDIR, tag, n), "wb").write(xd)
        print("pair %s #%d exit pc=%06x" % (tag, n, pc2), flush=True)
        send_recv(s, f, ("z0,%x,4" % ret).encode())
        send_recv(s, f, ("Z0,%x,4" % TARGET).encode())
        n += 1
        break
    if stray >= 200:
        break
print("remove entry:", send_recv(s, f, ("Z0,%x,4" % TARGET).encode()), flush=True)
send_recv(s, f, ("z0,%x,4" % TARGET).encode())
print("CAPTURE_DONE n=%d stray=%d" % (n, stray), flush=True)
s.close()
