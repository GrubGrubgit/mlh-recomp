# lift.py v1: 68k subset -> portable C (one C fn per entry label, goto labels inside)
# Handles: move.w Dn,$xxxx.w ; moveq ; nop ; rts ; lea.l $xxxx.w,aN ; clr.l (aN)[+] ;
#          btst.b #N,$disp(aN) ; bset.b #N,$disp(aN) ; bra/bne/beq to local label ;
#          move.l $xxxx.w,(aN)
import sys, re
src, dst = sys.argv[1], sys.argv[2]
lines = open(src).read().splitlines()
entries=[]; cur=None; groups={}
for ln in lines:
    s=ln.split(';',1)[0].rstrip()
    if not s.strip(): continue
    m=re.match(r'^([A-Za-z_][A-Za-z0-9_]*):\s*$', s.strip())
    if m:
        nm=m.group(1)
        if cur is None or (cur['items'] and cur['items'][-1][0]=='op' and cur['items'][-1][1] in ('rts',)):
            cur={'name':nm,'items':[]}; groups[nm]=cur; entries.append(nm)
        else:
            cur['items'].append(('label', nm))
        continue
    assert cur is not None, 'op outside label: '+ln
    cur['items'].append(('op', s.strip()))
def cname(s): return re.sub(r'[^A-Za-z0-9_]', '_', s)
def ea_w(addr):
    return addr if addr<0x8000 else 0xFF0000+addr
out=['#include "runtime.h"']
for e in entries: out.append('static void %s(void);' % cname(e))
for e in entries:
    g=groups[e]
    out.append('static void __attribute__((used)) %s(void) {' % cname(e))
    for kind, v in g['items']:
        if kind=='label':
            out.append('  %s:;' % cname(v))
            continue
        op=v
        m=re.match(r'move\.w\s+d([0-7]),\s*\$([0-9a-fA-F]+)\.w$', op)
        if m:
            d=int(m.group(1)); addr=int(m.group(2),16)
            out.append('  WR16(0x%X, cpu.D[%d] & 0xFFFF);' % (ea_w(addr), d))
            out.append('  { uint16_t _r = cpu.D[%d] & 0xFFFF; cpu.cycles += 4; move_flags16(_r); }' % d)
            continue
        m=re.match(r'move\.l\s+\$([0-9a-fA-F]+)\.w,\s*\(a([0-7])\)$', op)
        if m:
            addr=int(m.group(1),16); a=int(m.group(2))
            out.append('  { uint32_t _v = RD32(0x%X); WR32(cpu.A[%d], _v); cpu.cycles += 6; move_flags32(_v); }' % (ea_w(addr), a))
            continue
        m=re.match(r'moveq\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)
            if imm>=0x80: imm-=0x100
            d=int(m.group(2))
            out.append('  cpu.D[%d] = (uint32_t)(int32_t)%d; cpu.cycles += 2; move_flags32(cpu.D[%d]);' % (d, imm, d))
            continue
        if op=='nop':
            out.append('  cpu.cycles += 2;')
            continue
        if op=='rts':
            out.append('  return;')
            continue
        m=re.match(r'lea\.l\s+\$([0-9a-fA-F]+)\.w,\s*a([0-7])$', op)
        if m:
            addr=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] = 0x%X; cpu.cycles += 4;' % (a, ea_w(addr)))
            continue
        m=re.match(r'clr\.l\s+\(a([0-7])\)(\+)?$', op)
        if m:
            a=int(m.group(1)); post=m.group(2)
            out.append('  WR32(cpu.A[%d], 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 4;' % a)
            if post:
                out.append('  cpu.A[%d] += 4;' % a)
            continue
        m=re.match(r'btst\.b\s+#\$(\w+),\s*\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            bit=int(m.group(1),16); disp=int(m.group(2),16); a=int(m.group(3))
            out.append('  { uint8_t _b = RD8(cpu.A[%d] + 0x%X); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.cycles += 4; }' % (a, disp, bit))
            continue
        m=re.match(r'bset\.b\s+#\$(\w+),\s*\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            bit=int(m.group(1),16); disp=int(m.group(2),16); a=int(m.group(3))
            out.append('  { uint32_t _ea = cpu.A[%d] + 0x%X; uint8_t _b = RD8(_ea); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; WR8(_ea, _b | (1<<%d)); cpu.cycles += 4; }' % (a, disp, bit, bit))
            continue
        m=re.match(r'(bra|bne|beq)\.(b|w)\s+([A-Za-z_][A-Za-z0-9_]*)$', op)
        if m:
            how, tgt = m.group(1), m.group(3)
            if how=='bra': out.append('  goto %s;' % cname(tgt))
            elif how=='bne': out.append('  if (!(cpu.SR & 0x0004)) goto %s;' % cname(tgt))
            else: out.append('  if (cpu.SR & 0x0004) goto %s;' % cname(tgt))
            continue
        raise AssertionError('unhandled op: '+op)
    out.append('}')
open(dst,'w').write('\n'.join(out)+'\n')
print('lifted', len(entries), 'entries ->', dst)
