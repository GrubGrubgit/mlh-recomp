# lift.py v0: 68k subset -> portable C (one C fn per entry label)
import sys, re
src, dst = sys.argv[1], sys.argv[2]
lines = open(src).read().splitlines()
entries=[]; cur=None; groups={}
for ln in lines:
    s=ln.split(';',1)[0].rstrip()
    if not s.strip(): continue
    if re.match(r'^[A-Za-z_][A-Za-z0-9_]*:\s*$', s.strip()):
        nm=s.strip()[:-1]; cur={'name':nm,'ops':[]}; groups[nm]=cur; entries.append(nm); continue
    assert cur is not None, 'op outside label: '+ln
    cur['ops'].append(s.strip())
def cname(s): return re.sub(r'[^A-Za-z0-9_]', '_', s)
out=['#include "runtime.h"']
for e in entries: out.append('static void %s(void);' % cname(e))
for e in entries:
    g=groups[e]
    out.append('static void __attribute__((used)) %s(void) {' % cname(e))
    for op in g['ops']:
        m=re.match(r'move\.w\s+d([0-7]),\s*\$([0-9a-fA-F]+)\.w$', op)
        if m:
            d=int(m.group(1)); addr=int(m.group(2),16)
            ea=addr if addr<0x8000 else 0xFF0000+addr
            out.append('  WR16(0x%X, cpu.D[%d] & 0xFFFF); cpu.cycles += 0;' % (ea, d))
            out.append('  { uint16_t _r = cpu.D[%d] & 0xFFFF; cpu.cycles += 4; move_flags16(_r); }' % d)
            continue
        m=re.match(r'moveq\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16);
            if imm>=0x80: imm-=0x100
            d=int(m.group(2))
            out.append('  cpu.D[%d] = (uint32_t)(int32_t)%d; cpu.cycles += 2; move_flags32(cpu.D[%d]);' % (d, imm, d))
            continue
        if op=='nop':
            out.append('  cpu.cycles += 2;')
            continue
        m=re.match(r'lea\.l\s+\$([0-9a-fA-F]+)\.w,\s*a([0-7])$', op)
        if m:
            addr=int(m.group(1),16); a=int(m.group(2))
            ea=addr if addr<0x8000 else 0xFF0000+addr
            out.append('  cpu.A[%d] = 0x%X; cpu.cycles += 4;' % (a, ea))
            continue
        m=re.match(r'clr\.l\s+\(a([0-7])\)(\+)?$', op)
        if m:
            a=int(m.group(1)); post=m.group(2)
            out.append('  WR32(cpu.A[%d], 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 4;' % a)
            if post:
                out.append('  cpu.A[%d] += 4;' % a)
            continue
        if op=='rts':
            out.append('  return;')
            continue
        raise AssertionError('unhandled op: '+op)
    out.append('}')
open(dst,'w').write('\n'.join(out)+'\n')
print('lifted', len(entries), 'entries ->', dst)
