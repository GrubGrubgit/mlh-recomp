# lift.py v1: 68k subset -> portable C (one C fn per entry label, goto labels inside)
# Handles: move.w Dn,$xxxx.w ; moveq ; nop ; rts ; lea.l $xxxx.w,aN ; clr.l (aN)[+] ;
#          btst.b #N,$disp(aN) ; bset.b #N,$disp(aN) ; bra/bne/beq to local label ;
#          move.l $xxxx.w,(aN)
import sys, re
src, dst = sys.argv[1], sys.argv[2]
names={}
for _np in sys.argv[3:]:
    import csv as _csv
    _f=_csv.DictReader(open(_np))
    for _r in _f:
        try: names[int(_r['address'],16)]=_r['name']
        except Exception: pass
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
        m=re.match(r'(bra|bne|beq)\.(b|w)\s+\$([0-9a-fA-F]+)$', op)
        if m:
            how, ta = m.group(1), int(m.group(3),16)
            assert ta in names, 'branch to unknown '+chr(36)+'%x' % ta
            tgt = cname(names[ta]) if ta in names else cname(names.get(ta))
            if how=='bra': out.append('  goto %s;' % tgt)
            elif how=='bne': out.append('  if (!(cpu.SR & 0x0004)) goto %s;' % tgt)
            else: out.append('  if (cpu.SR & 0x0004) goto %s;' % tgt)
            continue
        m=re.match(r'(bra|bne|beq)\.(b|w)\s+([A-Za-z_][A-Za-z0-9_]*)$', op)
        if m:
            how, tgt = m.group(1), m.group(3)
            if how=='bra': out.append('  goto %s;' % cname(tgt))
            elif how=='bne': out.append('  if (!(cpu.SR & 0x0004)) goto %s;' % cname(tgt))
            else: out.append('  if (cpu.SR & 0x0004) goto %s;' % cname(tgt))
            continue
        m=re.match(r'move\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16); d=int(m.group(2))
            if imm>=0x8000: imm-=0x10000
            out.append('  cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | (0x%X & 0xFFFF); cpu.cycles += 2; move_flags16(cpu.D[%d] & 0xFFFF);' % (d, d, imm & 0xFFFF, d))
            continue
        m=re.match(r'move\.w\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); cpu.A[%d] += 2; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 4; move_flags16(_v); }' % (a, a, d, d))
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*-\(a([0-7])\)$', op)
        if m:
            d=int(m.group(1)); a=int(m.group(2))
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; cpu.A[%d] -= 2; WR16(cpu.A[%d], _v); cpu.cycles += 4; move_flags16(_v); }' % (d, a, a))
            continue
        m=re.match(r'move\.l\s+a([0-7]),\s*-\(a([0-7])\)$', op)
        if m:
            s2=int(m.group(1)); a=int(m.group(2))
            out.append('  { uint32_t _v = cpu.A[%d]; cpu.A[%d] -= 4; WR32(cpu.A[%d], _v); cpu.cycles += 4; move_flags32(_v); }' % (s2, a, a))
            continue
        m=re.match(r'lea\.l\s+-\$([0-9a-fA-F]+)\.w,\s*a([0-7])$', op)
        if m:
            n=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] = 0x%X; cpu.cycles += 4;' % (a, 0xFF0000 + (0x10000 - n)))
            continue
        m=re.match(r'lea\.l\s+\$([0-9a-fA-F]+)\.l,\s*a([0-7])$', op)
        if m:
            addr=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] = 0x%X; cpu.cycles += 4;' % (a, addr & 0xFFFFFF))
            continue
        m=re.match(r'lea\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*a([0-7])$', op)
        if m:
            neg = m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); a=int(m.group(4))
            out.append('  cpu.A[%d] = cpu.A[%d] %s 0x%X; cpu.cycles += 4;' % (a, b, '-' if neg else '+', n))
            continue
        m=re.match(r'movea\.l\s+\(a([0-7])\)\+,\s*a([0-7])$', op)
        if m:
            b=int(m.group(1)); a=int(m.group(2))
            out.append('  { cpu.A[%d] = RD32(cpu.A[%d]); cpu.A[%d] += 4; cpu.cycles += 4; }' % (a, b, b))
            continue
        m=re.match(r'movea\.l\s+a([0-7]),\s*a([0-7])$', op)
        if m:
            b=int(m.group(1)); a=int(m.group(2))
            out.append('  cpu.A[%d] = cpu.A[%d]; cpu.cycles += 2;' % (a, b))
            continue
        m=re.match(r'clr\.w\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  cpu.D[%d] &= 0xFFFF0000; cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 2;' % d)
            continue
        m=re.match(r'clr\.w\s+(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16)
            ea=(0xFF0000+(0x10000-n)) if neg else (n if n<0x8000 else 0xFF0000+n)
            out.append('  WR16(0x%X, 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 4;' % ea)
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            a2=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 2; move_flags16(_v); }' % (a2, d, d))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _v = RD16(0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 4; move_flags16(_v); }' % (ea, d, d))
            continue
        m=re.match(r'move\.w\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 4; move_flags16(_v); }' % (a, d, d))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint16_t _v = RD16(cpu.A[%d] %s 0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 4; move_flags16(_v); }' % (b, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            d=int(m.group(1)); neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; WR16(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 4; move_flags16(_v); }' % (d, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16); neg=m.group(2) is not None; n=int(m.group(3),16)
            if imm>=0x8000: imm-=0x10000
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _v = 0x%X; WR16(0x%X, _v); cpu.cycles += 4; move_flags16(_v); }' % (imm & 0xFFFF, ea))
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*\$([0-9a-fA-F]+)\.l$', op)
        if m:
            d=int(m.group(1)); addr=int(m.group(2),16)
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; WR16(0x%X, _v); cpu.cycles += 4; move_flags16(_v); }' % (d, addr & 0xFFFFFF))
            continue
        m=re.match(r'move\.w\s+-\$([0-9a-fA-F]+)\.w,\s*\$([0-9a-fA-F]+)\.l$', op)
        if m:
            n=int(m.group(1),16); addr=int(m.group(2),16)
            out.append('  { uint16_t _v = RD16(0x%X); WR16(0x%X, _v); cpu.cycles += 4; move_flags16(_v); }' % (0xFF0000+(0x10000-n), addr & 0xFFFFFF))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint32_t _v = RD32(0x%X); cpu.D[%d] = _v; cpu.cycles += 4; move_flags32(_v); }' % (ea, d))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); cpu.D[%d] = _v; cpu.cycles += 4; move_flags32(_v); }' % (a, d))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint32_t _v = RD32(cpu.A[%d] %s 0x%X); cpu.D[%d] = _v; cpu.cycles += 4; move_flags32(_v); }' % (b, '-' if neg else '+', n, d))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\.w,\s*\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); a=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint32_t _v = RD32(0x%X); WR32(cpu.A[%d], _v); cpu.cycles += 6; move_flags32(_v); }' % (ea, a))
            continue
        m=re.match(r'move\.l\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            d=int(m.group(1)); neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _v = cpu.D[%d]; WR32(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 6; move_flags32(_v); }' % (d, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.l\s+d([0-7]),\s*-\(a([0-7])\)$', op)
        if m:
            d=int(m.group(1)); a=int(m.group(2))
            out.append('  { uint32_t _v = cpu.D[%d]; cpu.A[%d] -= 4; WR32(cpu.A[%d], _v); cpu.cycles += 4; move_flags32(_v); }' % (d, a, a))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); cpu.A[%d] += 4; cpu.D[%d] = _v; cpu.cycles += 4; move_flags32(_v); }' % (a, a, d))
            continue
        m=re.match(r'tst\.(w|b)\s+d([0-7])$', op)
        if m:
            sz=m.group(1); d=int(m.group(2))
            out.append('  { cpu.cycles += 2; %s(cpu.D[%d] & 0x%s); }' % ('tst_flags16' if sz=='w' else 'tst_flags8', d, 'FFFF' if sz=='w' else 'FF'))
            continue
        m=re.match(r'tst\.(w|b)\s+\(a([0-7])\)$', op)
        if m:
            sz=m.group(1); a=int(m.group(2))
            out.append('  { cpu.cycles += 4; %s(%s(cpu.A[%d])); }' % ('tst_flags16' if sz=='w' else 'tst_flags8', 'RD16' if sz=='w' else 'RD8', a))
            continue
        m=re.match(r'tst\.(w|b)\s+(-)?\$([0-9a-fA-F]+)(\.w)?(\(a([0-7])\))?$', op)
        if m:
            sz=m.group(1); neg=m.group(2) is not None; n=int(m.group(3),16); hasan=m.group(5) is not None
            if hasan:
                b=int(m.group(6))
                out.append('  { cpu.cycles += 4; %s(%s(cpu.A[%d] %s 0x%X)); }' % ('tst_flags16' if sz=='w' else 'tst_flags8', 'RD16' if sz=='w' else 'RD8', b, '-' if neg else '+', n))
            else:
                ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
                out.append('  { cpu.cycles += 4; %s(%s(0x%X)); }' % ('tst_flags16' if sz=='w' else 'tst_flags8', 'RD16' if sz=='w' else 'RD8', ea))
            continue
        m=re.match(r'cmpi\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint8_t _d = RD8(cpu.A[%d] %s 0x%X); cpu.cycles += 4; cmp_flags8(_d, 0x%X); }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'cmpi\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _d = RD16(0x%X); cpu.cycles += 4; cmp_flags16(_d, 0x%X); }' % (ea, imm))
            continue
        m=re.match(r'(jsr|bsr)(\.\w+)?\s+([A-Za-z_][A-Za-z0-9_]*)$', op)
        if m:
            tgt = m.group(3)
            out.append('  %s();' % cname(tgt))
            continue
        m=re.match(r'(jsr|bsr)(\.\w+)?\s+\$([0-9a-fA-F]+)(\.\w+)?$', op)
        if m:
            ta=int(m.group(3),16)
            assert ta in names, 'jsr to unknown $%x' % ta
            out.append('  %s();' % cname(names[ta]))
            continue
        raise AssertionError('unhandled op: '+op)
    out.append('}')
open(dst,'w').write('\n'.join(out)+'\n')
print('lifted', len(entries), 'entries ->', dst)
