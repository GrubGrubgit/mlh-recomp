# lift.py v1: 68k subset -> portable C (one C fn per entry label, goto labels inside)
# Handles: move.w Dn,$xxxx.w ; moveq ; nop ; rts/rte/rtr/trapv ; move-sr/usp ; lea.l $xxxx.w,aN ; clr.l (aN)[+] ;
#          btst.b #N,$disp(aN) ; bset.b #N,$disp(aN) ; bra/bne/beq to local label ;
#          move.l $xxxx.w,(aN)
import sys, re
src, dst = sys.argv[1], sys.argv[2]
names={}
dismap={}
for _np in sys.argv[3:]:
    import csv as _csv
    _f=_csv.DictReader(open(_np))
    if 'dispatch' in _np:
        for _r in _f:
            try: dismap.setdefault(int(_r['base'],16),[]).append((int(_r['offset'],16),_r['target']))
            except Exception: pass
        continue
    for _r in _f:
        try: names[int(_r['address'],16)]=_r['name']
        except Exception: pass
lines = open(src).read().splitlines()
entries=[]; cur=None; groups={}
force_entry=False
strict=any(l.split(';',1)[0].strip()=='# ENTRY' for l in lines)  # v20_nosplit_20261206
for ln in lines:
    s=ln.split(';',1)[0].rstrip()
    if not s.strip(): continue
    if s.strip().startswith('#'):
        if s.strip()=='# ENTRY': force_entry=True
        continue
    m=re.match(r'^([A-Za-z_][A-Za-z0-9_]*):\s*$', s.strip())
    if m:
        nm=m.group(1)
        if force_entry or cur is None or ((not strict) and (cur['items'] and cur['items'][-1][0]=='op' and cur['items'][-1][1] in ('rts',))):
            cur={'name':nm,'items':[]}; groups[nm]=cur; entries.append(nm); force_entry=False
        else:
            cur['items'].append(('label', nm))
        continue
    assert cur is not None, 'op outside label: '+ln
    cur['items'].append(('op', s.strip()))
FULL = len(entries) > 100  # trip-wire scope: version-patch count asserts bind the full snip only; fixtures get best-effort patching
entry_of={}
for _e in entries:
    entry_of[_e]=_e
    for _k,_v in groups[_e]['items']:
        if _k=='label': entry_of[_v]=_e
def expand_regs(spec):
    regs=[]
    for part in spec.split('/'):
        m=re.match(r'^([da])([0-7])\-([da])([0-7])$', part)
        if m:
            assert m.group(1)==m.group(3)
            for n in range(int(m.group(2)), int(m.group(4))+1): regs.append((m.group(1), n))
        else:
            m=re.match(r'^([da])([0-7])$', part)
            assert m, 'bad regspec '+part
            regs.append((m.group(1), int(m.group(2))))
    regs.sort(key=lambda t: (0 if t[0]=='d' else 8)+t[1])
    return regs
BCC={'bra':None,'bne':'(~(cpu.SR>>2)&1)','beq':'(cpu.SR&0x0004)','bpl':'((~(cpu.SR>>3))&1)','bmi':'(cpu.SR&0x0008)','bcc':'(~(cpu.SR)&1)','bhs':'(~(cpu.SR)&1)','bcs':'(cpu.SR&0x0001)','blo':'(cpu.SR&0x0001)','bvc':'(~(cpu.SR>>1)&1)','bvs':'(cpu.SR&0x0002)','bge':'(((cpu.SR>>3)&1)==((cpu.SR>>1)&1))','blt':'(((cpu.SR>>3)&1)!=((cpu.SR>>1)&1))','bgt':'(!(cpu.SR&0x0004)&&(((cpu.SR>>3)&1)==((cpu.SR>>1)&1)))','ble':'((cpu.SR&0x0004)||(((cpu.SR>>3)&1)!=((cpu.SR>>1)&1)))','bhi':'((!(cpu.SR&0x0001))&&(!(cpu.SR&0x0004)))','bls':'(cpu.SR&0x0005)'}
def bcc(how,tgt,sz):
    assert how in BCC,'unknown branch '+how
    if BCC[how] is None: return 'cpu.cycles += 10; goto %s;'%tgt  # v35_cost_20261206
    return 'if (%s) { cpu.cycles += 10; goto %s; } cpu.cycles += %d;'%(BCC[how],tgt,12 if sz=='w' else 8)  # v35h_fix_20261206 (oracle: Bcc.W-nt=84MCLK=12, Bcc.B-nt=8)
def cname(s): return re.sub(r'[^A-Za-z0-9_]', '_', s)
def ea_w(addr):
    return addr if addr<0x8000 else 0xFF0000+addr
def ea_w_se(addr):  # v30_lea_se_20261206 (abs-short sign-extends to 32b on HW; 24b fold is bus-only)
    return (addr & 0xFFFF) if (addr & 0xFFFF)<0x8000 else 0xFFFF0000+(addr & 0xFFFF)
def _se16(v):  # v30_lea_se_20261206
    return (v & 0xFFFF) if (v & 0xFFFF)<0x8000 else 0xFFFF0000+(v & 0xFFFF)
entry_cnames=set()  # v20_nosplit_20261206
for _e in entries: entry_cnames.add(re.sub(r'[^A-Za-z0-9_]', '_', _e))
top_alias=set()  # v21_topalias_20261206: entries with a jump-to-own-head (loop, not call)
for _e in entries:
    _heads=set([_a for _a,_n in names.items() if cname(_n)==cname(_e)])
    for _k,_v in groups[_e]['items']:
        if _k!='op':
            continue
        _op=_v
        _isbr=_op.startswith(('bra.','bne.','beq.','bpl.','bmi.','bcc.','bhs.','bcs.','blo.','bvc.','bvs.','bge.','blt.','bgt.','ble.','bhi.','bls.','jmp ','db'))
        if not _isbr:
            continue
        _hit=False
        for _ha in _heads:
            if re.search(r'\$%x(?![0-9a-fA-F])' % _ha, _op):
                _hit=True
                break
        if not _hit and _e in re.findall(r'[A-Za-z_][A-Za-z0-9_]*', _op):
            _hit=True
        if _hit:
            top_alias.add(_e)
            break
out=['#include "runtime.h"']
for e in entries: out.append('static void %s(void);' % cname(e))
out.append('static void __attribute__((used)) dispatch(uint32_t a){ switch(a){')
_du_m={}
for _du_a,_du_n in names.items():
    _du_m.setdefault(_du_n,[]).append(_du_a)
for _du_e in entries:
    if _du_e in _du_m:
        for _du_a in sorted(_du_m[_du_e]):
            out.append('  case 0x%X: %s(); break;' % (_du_a, cname(_du_e)))
out.append('  default: break; } }')
for _ei, e in enumerate(entries):
    g=groups[e]
    _prev_op=""
    out.append('static void __attribute__((used)) %s(void) {' % cname(e))
    if e in top_alias:
        out.append('  %s_top:;' % cname(e))
    for kind, v in g['items']:
        if kind=='label':
            _prev_op=""
            out.append('  %s:;' % cname(v))
            continue
        op=v; _pp=_prev_op; _prev_op=op
        m=re.match(r'move\.w\s+d([0-7]),\s*\$([0-9a-fA-F]+)\.w$', op)
        if m:
            d=int(m.group(1)); addr=int(m.group(2),16)
            out.append('  WR16(0x%X, cpu.D[%d] & 0xFFFF);' % (ea_w(addr), d))
            out.append('  { uint16_t _r = cpu.D[%d] & 0xFFFF; cpu.cycles += 12; move_flags16(_r); }' % d)
            continue
        m=re.match(r'move\.l\s+\$([0-9a-fA-F]+)\.w,\s*\(a([0-7])\)$', op)
        if m:
            addr=int(m.group(1),16); a=int(m.group(2))
            out.append('  { uint32_t _v = RD32(0x%X); WR32(cpu.A[%d], _v); cpu.cycles += 24; move_flags32(_v); }' % (ea_w(addr), a))
            continue
        m=re.match(r'moveq\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)
            if imm>=0x80: imm-=0x100
            d=int(m.group(2))
            out.append('  cpu.D[%d] = (uint32_t)(int32_t)%d; cpu.cycles += 4; move_flags32(cpu.D[%d]);' % (d, imm, d))
            continue
        if op=='nop':
            out.append('  cpu.cycles += 4;  /* v35_cost_20261206 */')
            continue
        if op=='rts':
            out.append('  cpu.cycles += 16; return;  /* v35_cost_20261206 */')
            continue
        if op=='rte':
            out.append('  cpu.cycles += 20; return;  /* v25_rte_20261206 */  /* v35_cost +20 */')
            continue
        if op=='rtr':
            out.append('  cpu.cycles += 20; return;  /* v25_rtr_20261206 */  /* v35_cost +20 */')
            continue
        if op=='trapv':
            out.append('  if (cpu.SR & 0x0002) ml_trap((uint32_t)(cpu.SR & 0xFFFF), __func__); cpu.cycles += 4;  /* v25_trapv_20261206 */  /* v35_cost +4 */')
            continue
        m=re.match(r'lea\.l\s+\$([0-9a-fA-F]+)\.w,\s*a([0-7])$', op)
        if m:
            addr=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] = 0x%X; cpu.cycles += 8;' % (a, ea_w_se(addr)))  # v30_lea_se_20261206
            continue
        m=re.match(r'clr\.l\s+\(a([0-7])\)(\+)?$', op)
        if m:
            a=int(m.group(1)); post=m.group(2)
            out.append('  WR32(cpu.A[%d], 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 12;' % a)
            if post:
                out.append('  cpu.A[%d] += 4;' % a)
            continue
        m=re.match(r'btst(\.\w)?\s+#\$(\w+),\s*\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            bit=int(m.group(2),16); disp=int(m.group(3),16); a=int(m.group(4))
            out.append('  { uint8_t _b = RD8(cpu.A[%d] + 0x%X); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.cycles += 16; }' % (a, disp, bit))
            continue
        m=re.match(r'bset(\.\w)?\s+#\$(\w+),\s*\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            bit=int(m.group(2),16); disp=int(m.group(3),16); a=int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] + 0x%X; uint8_t _b = RD8(_ea); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; WR8(_ea, _b | (1<<%d)); cpu.cycles += 20; }' % (a, disp, bit, bit))
            continue
        m=re.match(r'(b\w+)\.(b|w)\s+\$([0-9a-fA-F]+)$', op)
        if m:  # v14_bsr_20261206 (bsr = call+return, even for own-head recursion)
            how, sz, ta = m.group(1), m.group(2), int(m.group(3),16)
            assert ta in names, 'branch to unknown '+chr(36)+'%x' % ta
            tgt = cname(names[ta]) if ta in names else cname(names.get(ta))
            if how == 'bsr':  # v23_bsr_fallthrough_20261206 (bsr = subroutine call like jsr: fall through; tail-position rts follows naturally)
                out.append('  cpu.cycles += 18; %s();' % tgt)  # v35h_fix_20261206 (oracle bsr=18)
                continue
            if entry_of.get(names[ta])==e:  # v21_topalias_20261206 (self-head = loop)
                if tgt not in entry_cnames:
                    out.append('  %s' % bcc(how, tgt, sz))
                else:  # v29_condselfloop_20261206 (conditional self-head keeps its condition)
                    out.append('  %s' % bcc(how, cname(e)+'_top', sz))
            elif BCC[how] is None:
                out.append('  cpu.cycles += 10; %s(); return;' % tgt)  # v35_cost_20261206
            else:
                out.append('  if (%s) { cpu.cycles += 10; %s(); return; } cpu.cycles += %d;' % (BCC[how], tgt, 12 if sz=='w' else 8))  # v35h_fix_20261206 (size-aware tail)
            continue
        m=re.match(r'(b\w+)\.(b|w)\s+([A-Za-z_][A-Za-z0-9_]*)$', op)
        if m:  # v14_bsr_20261206 (bsr = call+return, even for own-head recursion)
            how, sz, tgt = m.group(1), m.group(2), m.group(3)
            if how == 'bsr':  # v23_bsr_fallthrough_20261206 (bsr = subroutine call like jsr: fall through; tail-position rts follows naturally)
                out.append('  cpu.cycles += 18; %s();' % cname(tgt))  # v35h_fix_20261206 (oracle bsr=18)
                continue
            if entry_of.get(tgt)==e:  # v21_topalias_20261206 (self-head = loop)
                if cname(tgt) not in entry_cnames:
                    out.append('  %s' % bcc(how, cname(tgt), sz))
                else:  # v29_condselfloop_20261206 (conditional self-head keeps its condition)
                    out.append('  %s' % bcc(how, cname(e)+'_top', sz))
            elif BCC[how] is None:
                out.append('  cpu.cycles += 10; %s(); return;' % cname(tgt))  # v35_cost_20261206
            else:
                out.append('  if (%s) { cpu.cycles += 10; %s(); return; } cpu.cycles += %d;' % (BCC[how], cname(tgt), 12 if sz=='w' else 8))  # v35h_fix_20261206 (size-aware tail)
            continue
        m=re.match(r'move\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16); d=int(m.group(2))
            if imm>=0x8000: imm-=0x10000
            out.append('  cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | (0x%X & 0xFFFF); cpu.cycles += 8; move_flags16(cpu.D[%d] & 0xFFFF);' % (d, d, imm & 0xFFFF, d))
            continue
        m=re.match(r'move\.w\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); cpu.A[%d] += 2; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 8; move_flags16(_v); }' % (a, a, d, d))
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*-\(a([0-7])\)$', op)
        if m:
            d=int(m.group(1)); a=int(m.group(2))
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; cpu.A[%d] -= 2; WR16(cpu.A[%d], _v); cpu.cycles += 8; move_flags16(_v); }' % (d, a, a))
            continue
        m=re.match(r'move\.l\s+a([0-7]),\s*-\(a([0-7])\)$', op)
        if m:
            s2=int(m.group(1)); a=int(m.group(2))
            out.append('  { uint32_t _v = cpu.A[%d]; cpu.A[%d] -= 4; WR32(cpu.A[%d], _v); cpu.cycles += 12; move_flags32(_v); }' % (s2, a, a))
            continue
        m=re.match(r'lea\.l\s+-\$([0-9a-fA-F]+)\.w,\s*a([0-7])$', op)
        if m:
            n=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] = 0x%X; cpu.cycles += 8;' % (a, _se16(0x10000 - n)))  # v30_lea_se_20261206
            continue
        m=re.match(r'lea\.l\s+\$([0-9a-fA-F]+)\.l,\s*a([0-7])$', op)
        if m:
            addr=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] = 0x%X; cpu.cycles += 12;' % (a, addr & 0xFFFFFFFF))  # v35o_fix B8/B9: lea abs.l=84MCLK=12
            continue
        m=re.match(r'lea\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*a([0-7])$', op)
        if m:
            neg = m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); a=int(m.group(4))
            out.append('  cpu.A[%d] = cpu.A[%d] %s 0x%X; cpu.cycles += 8;' % (a, b, '-' if neg else '+', n))
            continue
        m=re.match(r'movea\.l\s+\(a([0-7])\)\+,\s*a([0-7])$', op)
        if m:
            b=int(m.group(1)); a=int(m.group(2))
            out.append('  { cpu.A[%d] = RD32(cpu.A[%d]); cpu.A[%d] += 4; cpu.cycles += 12; }' % (a, b, b))
            continue
        m=re.match(r'movea\.l\s+a([0-7]),\s*a([0-7])$', op)
        if m:
            b=int(m.group(1)); a=int(m.group(2))
            out.append('  cpu.A[%d] = cpu.A[%d]; cpu.cycles += 4;' % (a, b))
            continue
        m=re.match(r'clr\.w\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  cpu.D[%d] &= 0xFFFF0000; cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 4;' % d)
            continue
        m=re.match(r'clr\.w\s+(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16)
            ea=(0xFF0000+(0x10000-n)) if neg else (n if n<0x8000 else 0xFF0000+n)
            out.append('  WR16(0x%X, 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 16;' % ea)  # v35o_fix B8: clr.w abs.w=112MCLK=16
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            a2=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 4; move_flags16(_v); }' % (a2, d, d))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _v = RD16(0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 12; move_flags16(_v); }' % (ea, d, d))
            continue
        m=re.match(r'move\.w\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 8; move_flags16(_v); }' % (a, d, d))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint16_t _v = RD16(cpu.A[%d] %s 0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 12; move_flags16(_v); }' % (b, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            d=int(m.group(1)); neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; WR16(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 12; move_flags16(_v); }' % (d, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16); neg=m.group(2) is not None; n=int(m.group(3),16)
            if imm>=0x8000: imm-=0x10000
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _v = 0x%X; WR16(0x%X, _v); cpu.cycles += 16; move_flags16(_v); }' % (imm & 0xFFFF, ea))
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*\$([0-9a-fA-F]+)\.l$', op)
        if m:
            d=int(m.group(1)); addr=int(m.group(2),16) & 0xFFFFFF
            vdp_cyc = 18 if 0xC00004 <= addr <= 0xC00007 else 16  # debts 17/18 CLOSED 2026-12-07: oracle KIT-bracket mode 16 for non-VDP (Z80/pad/RAM) + VDP-data (n=11000+, zero variance); fork 4 bus x4 = 16; B12 control 18 kept
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; WR16(0x%X, _v); cpu.cycles += %d; move_flags16(_v); }' % (d, addr, vdp_cyc))
            continue
        m=re.match(r'move\.w\s+-\$([0-9a-fA-F]+)\.w,\s*\$([0-9a-fA-F]+)\.l$', op)
        if m:
            n=int(m.group(1),16); addr=int(m.group(2),16)
            out.append('  { uint16_t _v = RD16(0x%X); WR16(0x%X, _v); cpu.cycles += 20; move_flags16(_v); }' % (0xFF0000+(0x10000-n), addr & 0xFFFFFF))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint32_t _v = RD32(0x%X); cpu.D[%d] = _v; cpu.cycles += 16; move_flags32(_v); }' % (ea, d))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); cpu.D[%d] = _v; cpu.cycles += 12; move_flags32(_v); }' % (a, d))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint32_t _v = RD32(cpu.A[%d] %s 0x%X); cpu.D[%d] = _v; cpu.cycles += 16; move_flags32(_v); }' % (b, '-' if neg else '+', n, d))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\.w,\s*\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); a=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint32_t _v = RD32(0x%X); WR32(cpu.A[%d], _v); cpu.cycles += 24; move_flags32(_v); }' % (ea, a))
            continue
        m=re.match(r'move\.l\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            d=int(m.group(1)); neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _v = cpu.D[%d]; WR32(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 16; move_flags32(_v); }' % (d, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.l\s+d([0-7]),\s*-\(a([0-7])\)$', op)
        if m:
            d=int(m.group(1)); a=int(m.group(2))
            out.append('  { uint32_t _v = cpu.D[%d]; cpu.A[%d] -= 4; WR32(cpu.A[%d], _v); cpu.cycles += 12; move_flags32(_v); }' % (d, a, a))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); cpu.A[%d] += 4; cpu.D[%d] = _v; cpu.cycles += 12; move_flags32(_v); }' % (a, a, d))
            continue
        m=re.match(r'tst\.(w|b)\s+d([0-7])$', op)
        if m:
            sz=m.group(1); d=int(m.group(2))
            out.append('  { cpu.cycles += 4; %s(cpu.D[%d] & 0x%s); }' % ('tst_flags16' if sz=='w' else 'tst_flags8', d, 'FFFF' if sz=='w' else 'FF'))
            continue
        m=re.match(r'tst\.(w|b)\s+\(a([0-7])\)$', op)
        if m:
            sz=m.group(1); a=int(m.group(2))
            out.append('  { cpu.cycles += 8; %s(%s(cpu.A[%d])); }' % ('tst_flags16' if sz=='w' else 'tst_flags8', 'RD16' if sz=='w' else 'RD8', a))
            continue
        m=re.match(r'tst\.(w|b)\s+(-)?\$([0-9a-fA-F]+)(\.w)?(\(a([0-7])\))?$', op)
        if m:
            sz=m.group(1); neg=m.group(2) is not None; n=int(m.group(3),16); hasan=m.group(5) is not None
            if hasan:
                b=int(m.group(6))
                out.append('  { cpu.cycles += 12; %s(%s(cpu.A[%d] %s 0x%X)); }' % ('tst_flags16' if sz=='w' else 'tst_flags8', 'RD16' if sz=='w' else 'RD8', b, '-' if neg else '+', n))
            else:
                ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
                out.append('  { cpu.cycles += 12; %s(%s(0x%X)); }' % ('tst_flags16' if sz=='w' else 'tst_flags8', 'RD16' if sz=='w' else 'RD8', ea))
            continue
        m=re.match(r'cmpi\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint8_t _d = RD8(cpu.A[%d] %s 0x%X); cpu.cycles += 16; cmp_flags8(_d, 0x%X); }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'cmpi\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _d = RD16(0x%X); cpu.cycles += 16; cmp_flags16(_d, 0x%X); }' % (ea, imm))
            continue
        m=re.match(r'b(chg|clr)(\.\w)?\s+#\$(\w+),\s*\$([0-9a-fA-F]+)\(a([0-7])\)$', op)  # v13_bitchg_20261206 (groups: 1=how 2=size? 3=bit 4=disp 5=reg)
        if m:
            how, bit, disp, a = m.group(1), int(m.group(3),16), int(m.group(4),16), int(m.group(5))
            upd = '_b ^ (1<<%d)' % bit if how=='chg' else '_b & ~(1<<%d)' % bit
            out.append('  { uint32_t _ea = cpu.A[%d] + 0x%X; uint8_t _b = RD8(_ea); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; WR8(_ea, %s); cpu.cycles += 20; }' % (a, disp, bit, upd))
            continue
        m=re.match(r'move\.b\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            a2=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; cpu.cycles += 4; move_flags8(_v); }' % (a2, d, d))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint8_t _v = RD8(0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; cpu.cycles += 12; move_flags8(_v); }' % (ea, d, d))
            continue
        m=re.match(r'move\.b\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint8_t _v = RD8(cpu.A[%d]); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; cpu.cycles += 8; move_flags8(_v); }' % (a, d, d))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint8_t _v = RD8(cpu.A[%d] %s 0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; cpu.cycles += 12; move_flags8(_v); }' % (b, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'move\.b\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            d=int(m.group(1)); neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; WR8(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 12; move_flags8(_v); }' % (d, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { WR8(0x%X, 0x%X); cpu.cycles += 16; move_flags8(0x%X); }' % (ea, imm, imm))
            continue
        m=re.match(r'move\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { WR8(cpu.A[%d] %s 0x%X, 0x%X); cpu.cycles += 16; move_flags8(0x%X); }' % (b, '-' if neg else '+', n, imm, imm))
            continue
        m=re.match(r'movea\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*a([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); a=int(m.group(4))
            out.append('  cpu.A[%d] = RD32(cpu.A[%d] %s 0x%X); cpu.cycles += 16;' % (a, b, '-' if neg else '+', n))
            continue
        m=re.match(r'movea\.l\s+\(a([0-7])\),\s*a([0-7])$', op)
        if m:
            b=int(m.group(1)); a=int(m.group(2))
            out.append('  cpu.A[%d] = RD32(cpu.A[%d]); cpu.cycles += 12;' % (a, b))
            continue
        m=re.match(r'movem\.(l|w)\s+(\S+),\s*(.+)$', op)
        if m:
            sz, f1, f2 = m.group(1), m.group(2), m.group(3)
            is_store = bool(re.match(r'^[da]', f1))
            spec, ea = (f1, f2) if is_store else (f2, f1)
            regs = expand_regs(spec)
            step = 4 if sz=='l' else 2
            n = len(regs); _mmx=0; _mmi=0  # v35_movem_20261206
            mmx=re.match(r'(-)?(\$([0-9a-fA-F]+))?\(a([0-7]),d([0-7])(\.l)?\)$', ea)
            if mmx is not None:
                _nx=mmx.group(3)
                _ix='(int32_t)cpu.D[%d]' % int(mmx.group(5)) if mmx.group(6) else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % int(mmx.group(5))
                _bd=int(mmx.group(4))
                _ds=(' - 0x%X' % int(_nx,16)) if (mmx.group(1) and _nx) else ((' + 0x%X' % int(_nx,16)) if _nx else '')
                _k=len(out)
                out.append('  uint32_t _meabase%d = cpu.A[%d] + %s%s;' % (_k, _bd, _ix, _ds))
                base='_meabase%d' % _k; _mmx=1; _mmi=2  # v35_movem_20261206
            elif ea.startswith('-('):
                a=int(re.match(r'-\(a([0-7])\)', ea).group(1))
                assert all(not (t=='a' and num==a) for t,num in regs), 'movem self-sp '+op
                out.append('  cpu.A[%d] -= %d;' % (a, step*n))
                base='cpu.A[%d]' % a
            elif ea.endswith(')+'):
                a=int(re.match(r'\(a([0-7])\)\+', ea).group(1))
                assert all(not (t=='a' and num==a) for t,num in regs), 'movem self-sp '+op
                base='cpu.A[%d]' % a
            elif ea.startswith('('):
                a=int(re.match(r'\(a([0-7])\)', ea).group(1))
                base='cpu.A[%d]' % a
            elif re.match(r'\$([0-9a-fA-F]+)\(pc\)$', ea):  # v16_movempc_20261206 (d16(PC) pre-resolved absolute by pctext)
                base='0x%X' % int(re.match(r'\$([0-9a-fA-F]+)\(pc\)$', ea).group(1),16); _mmx=1  # v35_movem_20261206
            elif re.match(r'-\$([0-9a-fA-F]+)(\.[lw])?$', ea):  # v18_movemneg_20261206 (neg abs-word, e.g. -$4f7e.w)
                base='0x%X' % (0xFF0000+(0x10000-int(re.match(r'-\$([0-9a-fA-F]+)(\.[lw])?$', ea).group(1),16))); _mmx=1  # v35_movem_20261206
            elif ea.startswith('$') or ea.startswith('-$'):  # v19_movemnd_20261206 (neg disp(An), e.g. -$e(a6))
                mm=re.match(r'(-)?\$([0-9a-fA-F]+)(\.[lw])?(\(a([0-7])\))?$', ea)
                assert mm, 'movem ea '+op
                neg2=mm.group(1) is not None; nn=int(mm.group(2),16)
                if mm.group(4) is not None:
                    b2=int(mm.group(5))
                    base='cpu.A[%d] %s 0x%X' % (b2, '-' if neg2 else '+', nn); _mmx=1  # v35_movem_20261206
                else:
                    sfx3=mm.group(3)
                    if sfx3=='.l':
                        base='0x%X' % (((0-nn) if neg2 else nn) & 0xFFFFFF); _mmx=2  # v35_movem_20261206
                    else:
                        base='0x%X' % (((0-nn) if neg2 else (nn if nn<0x8000 else 0xFF0000+nn)) & 0xFFFFFF); _mmx=1  # v35_movem_20261206
            else:
                raise AssertionError('movem ea '+op)
            for idx,(t,num) in enumerate(regs):
                off=idx*step
                e2='(%s)+%d' % (base, off) if off else base
                if is_store:
                    src='cpu.D[%d]' % num if t=='d' else 'cpu.A[%d]' % num
                    if sz=='l': out.append('  WR32(%s, %s);' % (e2, src))
                    else: out.append('  WR16(%s, %s & 0xFFFF);' % (e2, src))
                else:
                    dstr='cpu.D[%d]' % num if t=='d' else 'cpu.A[%d]' % num
                    if sz=='l': out.append('  %s = RD32(%s);' % (dstr, e2))
                    else: out.append('  %s = (uint32_t)(int32_t)(int16_t)RD16(%s);' % (dstr, e2))
            out.append('  cpu.cycles += %d;' % (8 + 4*_mmx + n*(8 if sz=='l' else 4) + (0 if is_store else 4) + _mmi))  # v35_movem_20261206
            if ea.endswith(')+'):
                out.append('  cpu.A[%d] += %d;' % (a, step*n))
            continue
        m=re.match(r'move\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | 0x%X; cpu.cycles += 8; move_flags16(0x%X); }' % (d, d, imm, imm))
            continue
        m=re.match(r'add\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            a2=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint16_t _r; add_flags16(cpu.D[%d] & 0xFFFF, cpu.D[%d] & 0xFFFF, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 4; }' % (a2, d, d, d))
            continue
        m=re.match(r'add\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint16_t _r; add_flags16(cpu.D[%d] & 0xFFFF, 0x%X, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; }' % (d, imm, d, d))
            continue
        m=re.match(r'add\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint16_t _r; add_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d] %s 0x%X), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 12; }' % (d, b, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'add\.w\s+d([0-7]),\s*\(a([0-7])\)$', op)
        if m:
            a2=int(m.group(1)); b=int(m.group(2))
            out.append('  { uint16_t _s = cpu.D[%d] & 0xFFFF, _d = RD16(cpu.A[%d]); uint16_t _r; add_flags16(_d, _s, &_r); WR16(cpu.A[%d], _r); cpu.cycles += 12; }' % (a2, b, b))
            continue
        m=re.match(r'addq\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint16_t _r; add_flags16(cpu.D[%d] & 0xFFFF, 0x%X, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 4; }' % (d, imm, d, d))  # v35f_fix_20261206
            continue
        m=re.match(r'addq\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _r; add_flags16(RD16(0x%X), 0x%X, &_r); WR16(0x%X, _r); cpu.cycles += 16; }' % (ea, imm, ea))
            continue
        m=re.match(r'addq\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _r; add_flags16(RD16(_ea), 0x%X, &_r); WR16(_ea, _r); cpu.cycles += 16; }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'cmp\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { cpu.cycles += 8; cmp_flags16(cpu.D[%d] & 0xFFFF, 0x%X); }' % (d, imm))
            continue
        m=re.match(r'cmp\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            a2=int(m.group(1)); d=int(m.group(2))
            out.append('  { cpu.cycles += 4; cmp_flags16(cpu.D[%d] & 0xFFFF, cpu.D[%d] & 0xFFFF); }' % (d, a2))
            continue
        m=re.match(r'exg\.l\s+([da])([0-7]),\s*([da])([0-7])$', op)
        if m:
            t1,n1,t2,n2=m.group(1),int(m.group(2)),m.group(3),int(m.group(4))
            r1='cpu.D[%d]'%n1 if t1=='d' else 'cpu.A[%d]'%n1
            r2='cpu.D[%d]'%n2 if t2=='d' else 'cpu.A[%d]'%n2
            out.append('  { uint32_t _t = %s; %s = %s; %s = _t; cpu.cycles += 6; }' % (r1, r1, r2, r2))
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            d=int(m.group(1)); neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; WR16(0x%X, _v); cpu.cycles += 12; move_flags16(_v); }' % (d, ea))
            continue
        m=re.match(r'move\.l\s+([da])([0-7]),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            t,sr=m.group(1),int(m.group(2)); neg=m.group(3) is not None; n=int(m.group(4),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            src='cpu.D[%d]'%sr if t=='d' else 'cpu.A[%d]'%sr
            out.append('  { uint32_t _v = %s; WR32(0x%X, _v); cpu.cycles += 16; move_flags32(_v); }' % (src, ea))  # v35o_fix B8: move.l Dn/An,abs.w=112MCLK=16
            continue
        m=re.match(r'movea\.l\s+#\$([0-9a-fA-F]+),\s*a([0-7])$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            if imm>=0x80000000: imm-=0x100000000
            out.append('  cpu.A[%d] = 0x%X; cpu.cycles += 12;' % (a, imm & 0xFFFFFFFF))  # v27_moveal_imm_full32
            continue
        m=re.match(r'movea\.l\s+(-)?\$([0-9a-fA-F]+)(\.w|\.l),\s*a([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); wl=m.group(3); a=int(m.group(4))
            ea=((0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n) if wl=='.w' else (n & 0xFFFFFF)
            out.append('  cpu.A[%d] = RD32(0x%X); cpu.cycles += %d;' % (a, ea, 16 if wl == '.w' else 20))
            continue
        m=re.match(r'move\.w\s+#\$([0-9a-fA-F]+),\s*(.+)$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; dst2=m.group(2)
            mm=re.match(r'(-)?\$([0-9a-fA-F]+)(\.w|\.l)$', dst2)
            if mm:
                neg2=mm.group(1) is not None; nn=int(mm.group(2),16); wll=mm.group(3)
                ea=((0xFF0000+(0x10000-nn)) if neg2 or nn>=0x8000 else nn) if wll=='.w' else (nn & 0xFFFFFF)
                out.append('  { WR16(0x%X, 0x%X); cpu.cycles += %d; move_flags16(0x%X); }' % (ea, imm, (16 if wll == '.w' else 20), imm))
                continue
            mm=re.match(r'(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', dst2)
            if mm:
                neg2=mm.group(1) is not None; nn=int(mm.group(2),16); b2=int(mm.group(3))
                out.append('  { WR16(cpu.A[%d] %s 0x%X, 0x%X); cpu.cycles += 16; move_flags16(0x%X); }' % (b2, '-' if neg2 else '+', nn, imm, imm))  # v35o_fix B8: move.w #imm,disp=112MCLK=16
                continue
            mm=re.match(r'\(a([0-7])\)(\+)?$', dst2)
            if mm:
                b2=int(mm.group(1)); post=mm.group(2)
                out.append('  { WR16(cpu.A[%d], 0x%X); cpu.cycles += 12; move_flags16(0x%X); }' % (b2, imm, imm))  # v35m_fix_20261206 (oracle B4: move.w #imm,(An)=84MCLK=12, bus op+imm+write)
                if post: out.append('  cpu.A[%d] += 2;' % b2)
                continue
            mm=re.match(r'-\(a([0-7])\)$', dst2)
            if mm:
                b2=int(mm.group(1))
                out.append('  { cpu.A[%d] -= 2; WR16(cpu.A[%d], 0x%X); cpu.cycles += 12; move_flags16(0x%X); }' % (b2, b2, imm, imm))
                continue
            pass  # v26: unknown move.w-imm dst falls through (e.g. sr) to later patterns; truly-unknown ops still hit the final unhandled-op assert
        m=re.match(r'move\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; d=int(m.group(2))
            out.append('  { cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | 0x%X; cpu.cycles += 8; move_flags8(0x%X); }' % (d, d, imm, imm))
            continue
        m=re.match(r'move\.b\s+#\$([0-9a-fA-F]+),\s*\(a([0-7])\)(\+)?$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; b2=int(m.group(2)); post=m.group(3)
            out.append('  { WR8(cpu.A[%d], 0x%X); cpu.cycles += 12; move_flags8(0x%X); }' % (b2, imm, imm))
            if post: out.append('  cpu.A[%d] += 1;' % b2)
            continue
        m=re.match(r'move\.b\s+#\$([0-9a-fA-F]+),\s*\$([0-9a-fA-F]+)\.l$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; addr=int(m.group(2),16)
            out.append('  { WR8(0x%X, 0x%X); cpu.cycles += 20; move_flags8(0x%X); }' % (addr & 0xFFFFFF, imm, imm))  # v35i_fix_20261206 (bus 4+8+4+4=20)
            continue
        m=re.match(r'sub\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint16_t _r; sub_flags16(cpu.D[%d] & 0xFFFF, 0x%X, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; }' % (d, imm, d, d))
            continue
        m=re.match(r'sub\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            a2=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint16_t _r; sub_flags16(cpu.D[%d] & 0xFFFF, cpu.D[%d] & 0xFFFF, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 4; }' % (d, a2, d, d))
            continue
        m=re.match(r'sub\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint16_t _r; sub_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d] %s 0x%X), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 12; }' % (d, b, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'sub\.l\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint32_t _r; sub_flags32(cpu.D[%d], RD32(cpu.A[%d]), &_r); cpu.D[%d] = _r; cpu.cycles += 14; }' % (d, a, d))
            continue
        m=re.match(r'sub\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            a2=int(m.group(1)); d=int(m.group(2))
            out.append('  { uint32_t _r; sub_flags32(cpu.D[%d], cpu.D[%d], &_r); cpu.D[%d] = _r; cpu.cycles += 8; }' % (d, a2, d))
            continue
        m=re.match(r'asr\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint32_t _v = cpu.D[%d]; uint32_t _lo = (_v >> %d) & 1; int32_t _r = (int32_t)_v >> %d; cpu.D[%d] = (uint32_t)_r; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if (_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (8 + 2*%d); }' % (d, cnt-1, cnt, d, cnt))
            continue
        m=re.match(r'lsl\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; uint32_t _lo = (_v >> (16-%d)) & 1; uint16_t _r = (_v << %d) & 0xFFFF; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if ((int16_t)_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, cnt, d, d, cnt))
            continue
        m=re.match(r'lsr\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; uint32_t _lo = (_v >> (%d-1)) & 1; uint16_t _r = _v >> %d; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, cnt, d, d, cnt))
            continue
        m=re.match(r'tst\.l\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  { cpu.cycles += 4; tst_flags32(cpu.D[%d]); }' % d)
            continue
        m=re.match(r'tst\.l\s+(-)?\$([0-9a-fA-F]+)(\.w)?(\(a([0-7])\))?$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); hasan=m.group(4) is not None
            if hasan:
                b=int(m.group(5))
                out.append('  { cpu.cycles += 16; tst_flags32(RD32(cpu.A[%d] %s 0x%X)); }' % (b, '-' if neg else '+', n))
            else:
                ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
                out.append('  { cpu.cycles += 16; tst_flags32(RD32(0x%X)); }' % ea)
            continue
        m=re.match(r'tst\.l\s+\(a([0-7])\)$', op)
        if m:
            a=int(m.group(1))
            out.append('  { cpu.cycles += 12; tst_flags32(RD32(cpu.A[%d])); }' % a)
            continue
        m=re.match(r'clr\.(l|b)\s+d([0-7])$', op)
        if m:
            sz,d=m.group(1),int(m.group(2))
            if sz=='l': out.append('  cpu.D[%d] = 0; cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 6;' % d)
            else: out.append('  cpu.D[%d] &= 0xFFFFFF00; cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 4;' % d)
            continue
        m=re.match(r'clr\.(l|b)\s+\(a([0-7])\)$', op)
        if m:
            sz,a=m.group(1),int(m.group(2))
            if sz=='l': out.append('  WR32(cpu.A[%d], 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 12;' % a)
            else: out.append('  WR8(cpu.A[%d], 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 12;' % a)  # v35o_fix B8: clr.b (An)/(An)+=84MCLK=12
            continue
        m=re.match(r'clr\.(l|b)\s+(-)?\$([0-9a-fA-F]+)(\.w|\.l)?$', op)  # v15_clrhex_20261206 (hex disp)
        if m:
            sz,neg,n=m.group(1),m.group(2) is not None,int(m.group(3),16)
            suf=m.group(4)
            ea=(n & 0xFFFFFF) if suf=='.l' else ((0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n)
            if sz=='l': out.append('  WR32(0x%X, 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += %d;' % (ea, (20 if suf == '.l' else 24)))  # v35o_fix B8: clr.l abs.w=168MCLK=24
            else: out.append('  WR8(0x%X, 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += %d;' % (ea, (20 if suf == '.l' else 16)))  # v35o_fix B9: clr.b abs.w=112/abs.l=140
            continue
        m=re.match(r'clr\.(l|b)\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)  # v15_clrhex_20261206 (hex disp)
        if m:
            sz,neg,n,b=m.group(1),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            if sz=='l': out.append('  WR32(cpu.A[%d] %s 0x%X, 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 16;' % (b, '-' if neg else '+', n))
            else: out.append('  WR8(cpu.A[%d] %s 0x%X, 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 16;' % (b, '-' if neg else '+', n))  # v35o_fix B8: clr.b disp=112MCLK=16
            continue
        m=re.match(r'subq\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint16_t _r; sub_flags16(cpu.D[%d] & 0xFFFF, 0x%X, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 4; }' % (d, imm, d, d))  # v35f_fix_20261206
            continue
        m=re.match(r'subq\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _r; sub_flags16(RD16(0x%X), 0x%X, &_r); WR16(0x%X, _r); cpu.cycles += 16; }' % (ea, imm, ea))
            continue
        m=re.match(r'subq\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _r; sub_flags16(RD16(_ea), 0x%X, &_r); WR16(_ea, _r); cpu.cycles += 16; }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'db(ra|[a-z]{2})\s+d([0-7]),\s*(.+)$', op)
        if m:
            cc,d,targ=m.group(1),int(m.group(2)),m.group(3).strip()
            if targ.startswith('$'):
                ta=int(targ.lstrip('$').rstrip('.wl'),16)
                assert ta in names, 'dbra to unknown $%x' % ta
                tgt=cname(names[ta]); tentry=entry_of.get(names[ta])
            else:
                tgt=cname(targ); tentry=entry_of.get(targ)
            if cc=='ra':
                if tentry==e:  # v21_topalias_20261206 (self-head = loop)
                    if tgt not in entry_cnames:
                        out.append('  { uint16_t _c = (cpu.D[%d] & 0xFFFF) - 1; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _c; if (_c != 0xFFFF) { cpu.cycles += 10; goto %s; } cpu.cycles += 14; }' % (d, d, d, tgt))
                    else:
                        out.append('  { uint16_t _c = (cpu.D[%d] & 0xFFFF) - 1; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _c; if (_c != 0xFFFF) { cpu.cycles += 10; goto %s_top; } cpu.cycles += 14; }' % (d, d, d, cname(e)))
                else:
                    out.append('  { uint16_t _c = (cpu.D[%d] & 0xFFFF) - 1; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _c; if (_c != 0xFFFF) { cpu.cycles += 10; %s(); return; } cpu.cycles += 14; }' % (d, d, d, tgt))
            else:
                assert ('b'+cc) in BCC, 'unknown dbcc '+cc
                if tentry==e:  # v21_topalias_20261206 (self-head = loop)
                    if tgt not in entry_cnames:
                        out.append('  { if (%s) { cpu.cycles += 12; } else { uint16_t _c = (cpu.D[%d] & 0xFFFF) - 1; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _c; if (_c != 0xFFFF) { cpu.cycles += 10; goto %s; } cpu.cycles += 14; } }' % (BCC['b'+cc], d, d, d, tgt))
                    else:
                        out.append('  { if (%s) { cpu.cycles += 12; } else { uint16_t _c = (cpu.D[%d] & 0xFFFF) - 1; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _c; if (_c != 0xFFFF) { cpu.cycles += 10; goto %s_top; } cpu.cycles += 14; } }' % (BCC['b'+cc], d, d, d, cname(e)))
                else:
                    out.append('  { if (%s) { cpu.cycles += 12; } else { uint16_t _c = (cpu.D[%d] & 0xFFFF) - 1; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _c; if (_c != 0xFFFF) { cpu.cycles += 10; %s(); return; } cpu.cycles += 14; } }' % (BCC['b'+cc], d, d, d, tgt))
            continue
        m=re.match(r'cmpa\.([wl])\s+#\$([0-9a-fA-F]+),\s*a([0-7])$', op)
        if m:
            sz,imm,a=m.group(1),int(m.group(2),16),int(m.group(3))
            s32=(imm if imm<0x80000000 else imm-0x100000000) if sz=='l' else (imm if imm<0x8000 else imm-0x10000)
            out.append('  { cpu.cycles += %d; cmpa_flags32(cpu.A[%d], %d); }' % ((14 if sz == 'l' else 10), a, s32))
            continue
        m=re.match(r'cmpa\.w\s+d([0-7]),\s*a([0-7])$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.cycles += 6; cmpa_flags32(cpu.A[%d], (int16_t)(cpu.D[%d] & 0xFFFF)); }' % (a, d))
            continue
        m=re.match(r'eori\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm,neg,n,b=int(m.group(1),16)&0xFF,m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint8_t _r = RD8(_ea) ^ 0x%X; WR8(_ea, _r); cpu.SR &= ~0x0003; cpu.cycles += 20; move_flags8(_r); }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'clr\.(l|b)\s+\(a([0-7])\)(\+)?$', op)
        if m:
            sz,a,post=m.group(1),int(m.group(2)),m.group(3)
            if sz=='l': out.append('  WR32(cpu.A[%d], 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 12;' % a)
            else: out.append('  WR8(cpu.A[%d], 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 12;' % a)  # v35o_fix B8: clr.b (An)/(An)+=84MCLK=12
            if post: out.append('  cpu.A[%d] += %d;' % (a, 4 if sz=='l' else 1))
            continue
        m=re.match(r'clr\.(l|b)\s+-\(a([0-7])\)$', op)
        if m:
            sz,a=m.group(1),int(m.group(2))
            st=4 if sz=='l' else 1
            if sz=='l': out.append('  cpu.A[%d] -= %d; WR32(cpu.A[%d], 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 14;' % (a, st, a))
            else: out.append('  cpu.A[%d] -= %d; WR8(cpu.A[%d], 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 10;' % (a, st, a))
            continue
        m=re.match(r'clr\.w\s+\(a([0-7])\)(\+)?$', op)
        if m:
            a,post=int(m.group(1)),m.group(2)
            out.append('  WR16(cpu.A[%d], 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 12;' % a)  # v35n_fix_20261206 (oracle B7: clr.w (An)=84MCLK=12)
            if post: out.append('  cpu.A[%d] += 2;' % a)
            continue
        m=re.match(r'clr\.w\s+-\(a([0-7])\)$', op)
        if m:
            a=int(m.group(1))
            out.append('  cpu.A[%d] -= 2; WR16(cpu.A[%d], 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 12;' % (a, a))
            continue
        m=re.match(r'(jsr|bsr)(\.\w+)?\s+([A-Za-z_][A-Za-z0-9_]*)$', op)
        if m:
            tgt = m.group(3)
            out.append('  cpu.cycles += %d; %s();' % (20 if m.group(1) == 'jsr' else 18, cname(tgt)))  # v35_cost_20261206
            continue
        m=re.match(r'(jsr|bsr)(\.\w+)?\s+\$([0-9a-fA-F]+)(\.\w+)?$', op)
        if m:
            ta=int(m.group(3),16)
            assert ta in names, 'jsr to unknown $%x' % ta
            out.append('  cpu.cycles += %d; %s();' % ((24 if m.group(4) == '.l' else 20) if m.group(1) == 'jsr' else 18, cname(names[ta])))  # v35_cost_20261206
            continue
        m=re.match(r'neg\.w\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  { uint16_t _r; sub_flags16(0, cpu.D[%d] & 0xFFFF, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 4; }' % (d, d, d))
            continue
        m=re.match(r'ext\.w\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  { int16_t _r = (int8_t)(cpu.D[%d] & 0xFF); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | ((uint16_t)_r); cpu.cycles += 4; tst_flags16((uint16_t)_r); }' % (d, d, d))
            continue
        m=re.match(r'ext\.l\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  { int32_t _r = (int16_t)(cpu.D[%d] & 0xFFFF); cpu.D[%d] = (uint32_t)_r; cpu.cycles += 4; tst_flags32((uint32_t)_r); }' % (d, d))
            continue
        m=re.match(r'swap\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  { uint32_t _v = cpu.D[%d]; cpu.D[%d] = (_v << 16) | (_v >> 16); cpu.cycles += 4; }' % (d, d))
            continue
        m=re.match(r'and\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; d=int(m.group(2))
            out.append('  { uint8_t _r = (cpu.D[%d] & 0xFF) & 0x%X; cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 8; logic_flags8(_r); }' % (d, imm, d, d))
            continue
        m=re.match(r'eori\.b\s+#\$([0-9a-fA-F]+),\s*ccr$', op)
        if m:
            imm=int(m.group(1),16)&0xFF
            out.append('  { uint16_t _lo = (cpu.SR & 0xFF) ^ (0x%X & 0x1F); cpu.SR = (cpu.SR & 0xFF00) | _lo; cpu.cycles += 20; }' % imm)
            continue
        m=re.match(r'ori\.w\s+#\$([0-9a-fA-F]+),\s*sr$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF
            out.append('  cpu.SR |= 0x%X; cpu.cycles += 20;' % imm)  # v35r_fix B10: ori.w SR base=140MCLK=20 (v35o 22 was refresh-lump)
            continue
        m=re.match(r'move\.w\s+sr,\s*-\(a([0-7])\)$', op)
        if m:
            a=int(m.group(1))
            out.append('  { cpu.A[%d] -= 2; WR16(cpu.A[%d], cpu.SR); cpu.cycles += 18; }' % (a, a))  # v35o_fix B8/B9: moveSR-push=126MCLK=18
            continue
        m=re.match(r'cmp\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; d=int(m.group(2))
            out.append('  { cpu.cycles += 8; cmp_flags8(cpu.D[%d] & 0xFF, 0x%X); }' % (d, imm))
            continue
        m=re.match(r'cmp\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { cpu.cycles += 12; cmp_flags8(cpu.D[%d] & 0xFF, RD8(cpu.A[%d] %s 0x%X)); }' % (d, b, '-' if neg else '+', n))
            continue
        m=re.match(r'cmp\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { cpu.cycles += 18; cmp_flags32(cpu.D[%d], RD32(cpu.A[%d] %s 0x%X)); }' % (d, b, '-' if neg else '+', n))
            continue
        m=re.match(r'addq\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint8_t _r; add_flags8(RD8(_ea), 0x%X, &_r); WR8(_ea, _r); cpu.cycles += 16; }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'addq\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint8_t _r; add_flags8(RD8(0x%X), 0x%X, &_r); WR8(0x%X, _r); cpu.cycles += 16; }' % (ea, imm, ea))
            continue
        m=re.match(r'link\.w\s+a([0-7]),\s*#\$([0-9a-fA-F]+)$', op)
        if m:
            a=int(m.group(1)); imm=int(m.group(2),16)
            disp=imm if imm<0x8000 else imm-0x10000
            out.append('  { cpu.A[7] -= 4; WR32(cpu.A[7], cpu.A[%d]); cpu.A[%d] = cpu.A[7]; cpu.A[7] += (%d); cpu.cycles += 16; }' % (a, a, disp))
            continue
        m=re.match(r'(jsr|bsr)(\.\w+)?\s+\$([0-9a-fA-F]+)\(pc\)$', op)
        if m:
            ta=int(m.group(3),16)
            assert ta in names, 'jsr(pc) to unknown $%x' % ta
            out.append('  cpu.cycles += %d; %s();' % (20 if m.group(1) == 'jsr' else 18, cname(names[ta])))  # v35_cost_20261206
            continue
        m=re.match(r'(btst|bset|bchg|bclr)(\.\w)?\s+#\$(\w+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            how,bit,neg,n=m.group(1),int(m.group(3),16)&7,m.group(4) is not None,int(m.group(5),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            if how=='btst':
                out.append('  { uint8_t _b = RD8(0x%X); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.cycles += 16; }' % (ea, bit))
            else:
                upd='_b | (1<<%d)' % bit if how=='bset' else ('_b ^ (1<<%d)' % bit if how=='bchg' else '_b & ~(1<<%d)' % bit)
                out.append('  { uint8_t _b = RD8(0x%X); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; WR8(0x%X, %s); cpu.cycles += 20; }' % (ea, bit, ea, upd))
            continue
        m=re.match(r'bset\.l\s+#\$(\w+),\s*d([0-7])$', op)
        if m:
            bit=int(m.group(1),16)&31; d=int(m.group(2))
            out.append('  { if (cpu.D[%d] & (1u<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.D[%d] |= (1u<<%d); cpu.cycles += %d; }' % (d, bit, d, bit, (12 if bit>=16 else 10)))
            continue
        m=re.match(r'bset\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            dd,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint8_t _b = RD8(_ea); uint8_t _n = cpu.D[%d] & 7; if (_b & (1u<<_n)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; WR8(_ea, _b | (1u<<_n)); cpu.cycles += 16; }' % (b, '-' if neg else '+', n, dd))
            continue
        m=re.match(r'clr\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg,n,b=m.group(1) is not None,int(m.group(2),16),int(m.group(3))
            out.append('  WR16(cpu.A[%d] %s 0x%X, 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 16;' % (b, '-' if neg else '+', n))  # v35o_fix B9: clr.w disp=112MCLK=16
            continue
        m=re.match(r'movea\.w\s+#\$([0-9a-fA-F]+),\s*a([0-7])$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            v=imm if imm<0x8000 else imm-0x10000
            out.append('  cpu.A[%d] = 0x%X; cpu.cycles += 8;' % (a, v & 0xFFFFFFFF))
            continue
        m=re.match(r'movea\.w\s+a([0-7]),\s*a([0-7])$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  cpu.A[%d] = (uint32_t)(int32_t)(int16_t)(cpu.A[%d] & 0xFFFF); cpu.cycles += 4;' % (a, s))
            continue
        m=re.match(r'movea\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*a([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); a=int(m.group(4))
            out.append('  cpu.A[%d] = (uint32_t)(int32_t)(int16_t)RD16(cpu.A[%d] %s 0x%X); cpu.cycles += 12;' % (a, b, '-' if neg else '+', n))
            continue
        m=re.match(r'movea\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*a([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); a=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  cpu.A[%d] = (uint32_t)(int32_t)(int16_t)RD16(0x%X); cpu.cycles += 12;' % (a, ea))
            continue
        m=re.match(r'adda\.w\s+d([0-7]),\s*a([0-7])$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  cpu.A[%d] += (uint32_t)(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF); cpu.cycles += 8;' % (a, d))
            continue
        m=re.match(r'adda\.w\s+#\$([0-9a-fA-F]+),\s*a([0-7])$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            v=imm if imm<0x8000 else imm-0x10000
            out.append('  cpu.A[%d] += (%d); cpu.cycles += 12;' % (a, v))
            continue
        m=re.match(r'adda\.l\s+#\$([0-9a-fA-F]+),\s*a([0-7])$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] += 0x%X; cpu.cycles += 16;' % (a, imm))
            continue
        m=re.match(r'cmpa\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*a([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); a=int(m.group(4))
            out.append('  { cpu.cycles += 14; cmpa_flags32(cpu.A[%d], (int32_t)(int16_t)RD16(cpu.A[%d] %s 0x%X)); }' % (a, b, '-' if neg else '+', n))
            continue
        m=re.match(r'cmpa\.l\s+\(a([0-7])\),\s*a([0-7])$', op)
        if m:
            b,a=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.cycles += 14; cmpa_flags32(cpu.A[%d], (int32_t)RD32(cpu.A[%d])); }' % (a, b))
            continue
        m=re.match(r'cmpa\.l\s+(-)?\$([0-9a-fA-F]+)(\.w)?(\(a([0-7])\))?,\s*a([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); hasan=m.group(4) is not None; a=int(m.group(6))
            if hasan:
                b=int(m.group(5))
                out.append('  { cpu.cycles += 18; cmpa_flags32(cpu.A[%d], (int32_t)RD32(cpu.A[%d] %s 0x%X)); }' % (a, b, '-' if neg else '+', n))
            else:
                ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
                out.append('  { cpu.cycles += 18; cmpa_flags32(cpu.A[%d], (int32_t)RD32(0x%X)); }' % (a, ea))
            continue
        m=re.match(r'cmpa\.l\s+-\(a([0-7])\),\s*a([0-7])$', op)
        if m:
            b,a=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.cycles += 16; cmpa_flags32(cpu.A[%d], (int32_t)RD32(cpu.A[%d])); }' % (a, b))
            continue
        m=re.match(r'cmp\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { cpu.cycles += 12; cmp_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d] %s 0x%X)); }' % (d, b, '-' if neg else '+', n))
            continue
        m=re.match(r'cmp\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { cpu.cycles += 12; cmp_flags16(cpu.D[%d] & 0xFFFF, RD16(0x%X)); }' % (d, ea))
            continue
        m=re.match(r'cmpi\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { cpu.cycles += 16; cmp_flags16(RD16(cpu.A[%d] %s 0x%X), 0x%X); }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'cmpi\.l\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16); neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { cpu.cycles += 24; cmp_flags32(RD32(cpu.A[%d] %s 0x%X), 0x%X); }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'cmpi\.l\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16); neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { cpu.cycles += 24; cmp_flags32(RD32(0x%X), 0x%X); }' % (ea, imm))
            continue
        m=re.match(r'andi\.w\s+#\$([0-9a-fA-F]+),\s*sr$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF
            out.append('  cpu.SR &= 0x%X; cpu.cycles += 20;' % imm)
            continue
        m=re.match(r'lsr\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; uint32_t _lo = (_v >> (%d-1)) & 1; uint8_t _r = _v >> %d; cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, cnt, d, d, cnt))
            continue
        m=re.match(r'asl\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            pmask=(((1<<(cnt+1))-1) << (16-cnt-1)) & 0xFFFF
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; uint32_t _lo = (_v >> (16-%d)) & 1; uint16_t _r = (_v << %d) & 0xFFFF; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; uint16_t _w = _v & 0x%X; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if (_w != 0 && _w != 0x%X) cpu.SR |= 0x0002; if ((int16_t)_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, cnt, d, d, pmask, pmask, cnt))
            continue
        m=re.match(r'asl\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            pmask=(((1<<(cnt+1))-1) << (32-cnt-1)) & 0xFFFFFFFF
            out.append('  { uint32_t _v = cpu.D[%d]; uint32_t _lo = (_v >> (32-%d)) & 1; uint32_t _r = _v << %d; cpu.D[%d] = _r; uint32_t _w = _v & 0x%X; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if (_w != 0 && _w != 0x%X) cpu.SR |= 0x0002; if ((int32_t)_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (8 + 2*%d); }' % (d, cnt, cnt, d, pmask, pmask, cnt))
            continue
        m=re.match(r'asr\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; uint32_t _lo = (_v >> (%d-1)) & 1; uint16_t _r = (uint16_t)((int16_t)_v >> %d); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if ((int16_t)_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, cnt, d, d, cnt))
            continue
        m=re.match(r'and\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) & 0x%X; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; and_flags16(_r); }' % (d, imm, d, d))
            continue
        m=re.match(r'or\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) | 0x%X; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; or_flags16(_r); }' % (d, imm, d, d))
            continue
        m=re.match(r'or\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) | RD16(0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 12; or_flags16(_r); }' % (d, ea, d, d))
            continue
        m=re.match(r'eori\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) ^ 0x%X; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; eor_flags16(_r); }' % (d, imm, d, d))
            continue
        m=re.match(r'eor\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) ^ (cpu.D[%d] & 0xFFFF); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 4; eor_flags16(_r); }' % (d, s, d, d))
            continue
        m=re.match(r'mulu\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _r = (cpu.D[%d] & 0xFFFF) * (cpu.D[%d] & 0xFFFF); cpu.D[%d] = _r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r & 0x80000000) cpu.SR |= 0x0008; cpu.cycles += 38; }' % (s, d, d))
            continue
        m=re.match(r'mulu\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint32_t _r = (cpu.D[%d] & 0xFFFF) * 0x%X; cpu.D[%d] = _r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r & 0x80000000) cpu.SR |= 0x0008; cpu.cycles += 38; }' % (d, imm, d))
            continue
        m=re.match(r'andi\.b\s+#\$([0-9a-fA-F]+),\s*ccr$', op)
        if m:
            imm=int(m.group(1),16)&0xFF
            out.append('  { uint16_t _lo = (cpu.SR & 0xFF) & (0x%X & 0x1F); cpu.SR = (cpu.SR & 0xFF00) | _lo; cpu.cycles += 20; }' % imm)
            continue
        m=re.match(r's([tf])\.b\s+d([0-7])$', op)
        if m:
            cc,d=m.group(1),int(m.group(2))
            out.append('  cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | 0x%s; cpu.cycles += %d;' % (d, d, 'FF' if cc == 't' else '00', 6 if cc == 't' else 4))
            continue
        m=re.match(r's([a-z]{2})\.b\s+d([0-7])$', op)
        if m:
            cc,d=m.group(1),int(m.group(2))
            assert ('b'+cc) in BCC, 'unknown scc '+cc
            out.append('  cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | ((%s) ? 0xFF : 0x00); cpu.cycles += ((%s) ? 6 : 4);' % (d, d, BCC['b'+cc], BCC['b'+cc]))
            continue
        m=re.match(r'btst\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            dd,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint8_t _b = RD8(cpu.A[%d] %s 0x%X); uint8_t _n = cpu.D[%d] & 7; if (_b & (1u<<_n)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.cycles += 12; }' % (b, '-' if neg else '+', n, dd))
            continue
        m=re.match(r'add\.b\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _r; add_flags8(cpu.D[%d] & 0xFF, cpu.D[%d] & 0xFF, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 4; }' % (d, s, d, d))
            continue
        m=re.match(r'add\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; d=int(m.group(2))
            out.append('  { uint8_t _r; add_flags8(cpu.D[%d] & 0xFF, 0x%X, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 8; }' % (d, imm, d, d))
            continue
        m=re.match(r'add\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint8_t _r; add_flags8(cpu.D[%d] & 0xFF, RD8(cpu.A[%d] %s 0x%X), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 12; }' % (d, b, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'add\.b\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint8_t _r; add_flags8(cpu.D[%d] & 0xFF, RD8(0x%X), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 12; }' % (d, ea, d, d))
            continue
        m=re.match(r'sub\.b\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _r; sub_flags8(cpu.D[%d] & 0xFF, cpu.D[%d] & 0xFF, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 4; }' % (d, s, d, d))
            continue
        m=re.match(r'sub\.b\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint8_t _r; sub_flags8(cpu.D[%d] & 0xFF, RD8(0x%X), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 12; }' % (d, ea, d, d))
            continue
        m=re.match(r'sub\.b\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint8_t _r; sub_flags8(RD8(_ea), cpu.D[%d] & 0xFF, &_r); WR8(_ea, _r); cpu.cycles += 16; }' % (b, '-' if neg else '+', n, s))
            continue
        m=re.match(r'add\.w\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r; add_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d]), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.A[%d] += 2; cpu.cycles += 8; }' % (d, a, d, d, a))
            continue
        m=re.match(r'sub\.w\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r; sub_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d]), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.A[%d] += 2; cpu.cycles += 8; }' % (d, a, d, d, a))
            continue
        m=re.match(r'sub\.w\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r; sub_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d]), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; }' % (d, a, d, d))
            continue
        m=re.match(r'sub\.w\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _r; sub_flags16(RD16(_ea), cpu.D[%d] & 0xFFFF, &_r); WR16(_ea, _r); cpu.cycles += 16; }' % (b, '-' if neg else '+', n, s))
            continue
        m=re.match(r'sub\.w\s+d([0-7]),\s*\(a([0-7])\)$', op)
        if m:
            s,b=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r; sub_flags16(RD16(cpu.A[%d]), cpu.D[%d] & 0xFFFF, &_r); WR16(cpu.A[%d], _r); cpu.cycles += 12; }' % (b, s, b))
            continue
        m=re.match(r'btst\.l\s+#\$(\w+),\s*d([0-7])$', op)
        if m:
            bit=int(m.group(1),16)&31; d=int(m.group(2))
            out.append('  { if (cpu.D[%d] & (1u<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.cycles += 10; }' % (d, bit))
            continue
        m=re.match(r'btst\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _n = cpu.D[%d] & 31; if (cpu.D[%d] & (1u<<_n)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.cycles += 6; }' % (s, d))
            continue
        m=re.match(r'lea\.l\s+\(a([0-7])\),\s*a([0-7])$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  cpu.A[%d] = cpu.A[%d]; cpu.cycles += 4;' % (a, s))
            continue
        m=re.match(r'lea\.l\s+\$([0-9a-fA-F]+)\(pc\),\s*a([0-7])$', op)
        if m:
            ta=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] = 0x%X; cpu.cycles += 8;' % (a, ta))
            continue
        m=re.match(r'addq\.l\s+#\$([0-9a-fA-F]+),\s*a([0-7])$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] += 0x%X; cpu.cycles += 8;' % (a, imm))
            continue
        m=re.match(r'cmp\.w\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.cycles += 8; cmp_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d])); }' % (d, a))
            continue
        m=re.match(r'move\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _v = cpu.D[%d]; cpu.D[%d] = _v; cpu.cycles += 4; move_flags32(_v); }' % (s, d))
            continue
        m=re.match(r'move\.l\s+d([0-7]),\s*\(a([0-7])\)$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _v = cpu.D[%d]; WR32(cpu.A[%d], _v); cpu.cycles += 12; move_flags32(_v); }' % (d, a))
            continue
        m=re.match(r'move\.l\s+a([0-7]),\s*\(a([0-7])\)$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _v = cpu.A[%d]; WR32(cpu.A[%d], _v); cpu.cycles += 12; move_flags32(_v); }' % (s, a))
            continue
        m=re.match(r'move\.l\s+a([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint32_t _v = cpu.A[%d]; WR32(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 16; move_flags32(_v); }' % (s, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.l\s+a([0-7]),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            s,neg,n=int(m.group(1)),m.group(2) is not None,int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint32_t _v = cpu.A[%d]; WR32(0x%X, _v); cpu.cycles += 16; move_flags32(_v); }' % (s, ea))
            continue
        m=re.match(r'move\.l\s+d([0-7]),\s*\(a([0-7])\)\+$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _v = cpu.D[%d]; WR32(cpu.A[%d], _v); cpu.A[%d] += 4; cpu.cycles += 12; move_flags32(_v); }' % (d, a, a))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\)\+,\s*\(a([0-7])\)\+$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); cpu.A[%d] += 4; WR32(cpu.A[%d], _v); cpu.A[%d] += 4; cpu.cycles += 20; move_flags32(_v); }' % (s, s, a, a))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            a,neg,n=int(m.group(1)),m.group(2) is not None,int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); WR32(0x%X, _v); cpu.cycles += 24; move_flags32(_v); }' % (a, ea))
            continue
        m=re.match(r'move\.w\s+a([0-7]),\s*-\(a([0-7])\)$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _v = cpu.A[%d] & 0xFFFF; cpu.A[%d] -= 2; WR16(cpu.A[%d], _v); cpu.cycles += 8; move_flags16(_v); }' % (s, a, a))
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*\(a([0-7])\)$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; WR16(cpu.A[%d], _v); cpu.cycles += 8; move_flags16(_v); }' % (d, a))
            continue
        m=re.match(r'move\.w\s+a([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint16_t _v = cpu.A[%d] & 0xFFFF; WR16(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 12; move_flags16(_v); }' % (s, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.w\s+a([0-7]),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            s,neg,n=int(m.group(1)),m.group(2) is not None,int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _v = cpu.A[%d] & 0xFFFF; WR16(0x%X, _v); cpu.cycles += 12; move_flags16(_v); }' % (s, ea))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*-\(a([0-7])\)$', op)
        if m:
            neg,n,b,a=m.group(1) is not None,int(m.group(2),16),int(m.group(3)),int(m.group(4))
            out.append('  { uint16_t _v = RD16(cpu.A[%d] %s 0x%X); cpu.A[%d] -= 2; WR16(cpu.A[%d], _v); cpu.cycles += 8; move_flags16(_v); }' % (b, '-' if neg else '+', n, a, a))
            continue
        m=re.match(r'move\.w\s+\(a([0-7])\),\s*-\(a([0-7])\)$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); cpu.A[%d] -= 2; WR16(cpu.A[%d], _v); cpu.cycles += 8; move_flags16(_v); }' % (s, a, a))
            continue
        m=re.match(r'move\.w\s+\$([0-9a-fA-F]+)\.l,\s*d([0-7])$', op)
        if m:
            addr=int(m.group(1),16)&0xFFFFFF; d=int(m.group(2))
            vdp_cyc = 18 if 0xC00004 <= addr <= 0xC00007 else (16 if 0xC00008 <= addr <= 0xC0000F else 12)  # v35r_fix B10: VDP status=18/HVC=16, else 12
            out.append('  { uint16_t _v = RD16(0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += %d; move_flags16(_v); }' % (addr, d, d, vdp_cyc))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*\(a([0-7])\)$', op)
        if m:
            neg,n,a=m.group(1) is not None,int(m.group(2),16),int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _v = RD16(0x%X); WR16(cpu.A[%d], _v); cpu.cycles += 16; move_flags16(_v); }' % (ea, a))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg1,n1,neg2,n2,b=m.group(1) is not None,int(m.group(2),16),m.group(3) is not None,int(m.group(4),16),int(m.group(5))
            ea1=(0xFF0000+(0x10000-n1)) if neg1 or n1>=0x8000 else n1
            out.append('  { uint16_t _v = RD16(0x%X); WR16(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 12; move_flags16(_v); }' % (ea1, b, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg1,n1,b1,neg2,n2,b2=m.group(1) is not None,int(m.group(2),16),int(m.group(3)),m.group(4) is not None,int(m.group(5),16),int(m.group(6))
            out.append('  { uint16_t _v = RD16(cpu.A[%d] %s 0x%X); WR16(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 12; move_flags16(_v); }' % (b1, '-' if neg1 else '+', n1, b2, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'move\.w\s+\(a([0-7])\)\+,\s*sr$', op)
        if m:
            a=int(m.group(1))
            out.append('  { cpu.SR = RD16(cpu.A[%d]); cpu.A[%d] += 2; cpu.cycles += 18; }' % (a, a))  # v35r_fix B10: moveSR-restore=126MCLK=18
            continue
        m=re.match(r'move\.b\s+d([0-7]),\s*\(a([0-7])\)$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; WR8(cpu.A[%d], _v); cpu.cycles += 8; move_flags8(_v); }' % (d, a))
            continue
        m=re.match(r'move\.b\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _v = RD8(cpu.A[%d]); cpu.A[%d] += 1; cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; cpu.cycles += 8; move_flags8(_v); }' % (a, a, d, d))
            continue
        m=re.match(r'move\.b\s+d([0-7]),\s*\(a([0-7])\)\+$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; WR8(cpu.A[%d], _v); cpu.A[%d] += 1; cpu.cycles += 8; move_flags8(_v); }' % (d, a, a))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg1,n1,b1,neg2,n2,b2=m.group(1) is not None,int(m.group(2),16),int(m.group(3)),m.group(4) is not None,int(m.group(5),16),int(m.group(6))
            out.append('  { uint8_t _v = RD8(cpu.A[%d] %s 0x%X); WR8(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 20; move_flags8(_v); }' % (b1, '-' if neg1 else '+', n1, b2, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'movea\.w\s+\(a([0-7])\)\+,\s*a([0-7])$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.A[%d] = (uint32_t)(int32_t)(int16_t)RD16(cpu.A[%d]); cpu.A[%d] += 2; cpu.cycles += 8; }' % (a, s, s))
            continue
        m=re.match(r'lsl\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; uint32_t _lo = (_v >> (8-%d)) & 1; uint8_t _r = (_v << %d) & 0xFF; cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if ((int8_t)_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, cnt, d, d, cnt))
            continue
        m=re.match(r'lsr\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint32_t _v = cpu.D[%d]; uint32_t _lo = (_v >> (%d-1)) & 1; uint32_t _r = _v >> %d; cpu.D[%d] = _r; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (8 + 2*%d); }' % (d, cnt, cnt, d, cnt))
            continue
        m=re.match(r'lsl\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint32_t _v = cpu.D[%d]; uint32_t _lo = (_v >> (32-%d)) & 1; uint32_t _r = _v << %d; cpu.D[%d] = _r; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if ((int32_t)_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (8 + 2*%d); }' % (d, cnt, cnt, d, cnt))
            continue
        m=re.match(r'lsr\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; uint32_t _lo = (_v >> (%d-1)) & 1; uint16_t _r = _v >> %d; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, cnt, d, d, cnt))
            continue
        m=re.match(r'lsl\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; uint32_t _lo = (_v >> (16-%d)) & 1; uint16_t _r = (_v << %d) & 0xFFFF; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if ((int16_t)_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, cnt, d, d, cnt))
            continue
        m=re.match(r'not\.w\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  { uint16_t _r = (~cpu.D[%d]) & 0xFFFF; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r & 0x8000) cpu.SR |= 0x0008; cpu.cycles += 4; }' % (d, d, d))
            continue
        m=re.match(r'eor\.b\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _r = (cpu.D[%d] & 0xFF) ^ (cpu.D[%d] & 0xFF); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 4; eor_flags8(_r); }' % (d, s, d, d))
            continue
        m=re.match(r'or\.b\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _r = (cpu.D[%d] & 0xFF) | (cpu.D[%d] & 0xFF); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 4; logic_flags8(_r); }' % (d, s, d, d))
            continue
        m=re.match(r'or\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint8_t _r = (cpu.D[%d] & 0xFF) | RD8(cpu.A[%d] %s 0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 12; logic_flags8(_r); }' % (d, b, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'or\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; d=int(m.group(2))
            out.append('  { uint8_t _r = (cpu.D[%d] & 0xFF) | 0x%X; cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 8; logic_flags8(_r); }' % (d, imm, d, d))
            continue
        m=re.match(r'eori\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; d=int(m.group(2))
            out.append('  { uint8_t _r = (cpu.D[%d] & 0xFF) ^ 0x%X; cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 8; eor_flags8(_r); }' % (d, imm, d, d))
            continue
        m=re.match(r'eori\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _r = RD16(0x%X) ^ 0x%X; WR16(0x%X, _r); cpu.cycles += 20; eor_flags16(_r); }' % (ea, imm, ea))
            continue
        m=re.match(r'st\.b\s+(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  WR8(0x%X, 0xFF); cpu.cycles += 16;' % ea)  # v35o_fix B8: st.b abs.w=112MCLK=16
            continue
        m=re.match(r'st\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3))
            out.append('  WR8(cpu.A[%d] %s 0x%X, 0xFF); cpu.cycles += 12;' % (b, '-' if neg else '+', n))
            continue
        m=re.match(r'subq\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; d=int(m.group(2))
            out.append('  { uint8_t _r; sub_flags8(cpu.D[%d] & 0xFF, 0x%X, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 4; }' % (d, imm, d, d))  # v35f_fix_20261206
            continue
        m=re.match(r'subq\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint8_t _r; sub_flags8(RD8(_ea), 0x%X, &_r); WR8(_ea, _r); cpu.cycles += 16; }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'subq\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint8_t _r; sub_flags8(RD8(0x%X), 0x%X, &_r); WR8(0x%X, _r); cpu.cycles += 16; }' % (ea, imm, ea))
            continue
        m=re.match(r'addq\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; d=int(m.group(2))
            out.append('  { uint8_t _r; add_flags8(cpu.D[%d] & 0xFF, 0x%X, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 4; }' % (d, imm, d, d))  # v35f_fix_20261206
            continue
        m=re.match(r'cmp\.w\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _s = RD16(cpu.A[%d]); cpu.A[%d] += 2; cpu.cycles += 8; cmp_flags16(cpu.D[%d] & 0xFFFF, _s); }' % (a, a, d))
            continue
        m=re.match(r'add\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _r; add_flags16(cpu.D[%d] & 0xFFFF, RD16(0x%X), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 12; }' % (d, ea, d, d))
            continue
        m=re.match(r'or\.w\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            s,neg,n=int(m.group(1)),m.group(2) is not None,int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _r = RD16(0x%X) | (cpu.D[%d] & 0xFFFF); WR16(0x%X, _r); cpu.cycles += 16; or_flags16(_r); }' % (ea, s, ea))
            continue
        m=re.match(r'or\.w\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _s = RD16(cpu.A[%d]); cpu.A[%d] += 2; uint16_t _r = (cpu.D[%d] & 0xFFFF) | _s; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; or_flags16(_r); }' % (a, a, d, d, d))
            continue
        m=re.match(r'or\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) | RD16(cpu.A[%d] %s 0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 12; or_flags16(_r); }' % (d, b, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'add\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _r; add_flags32(cpu.D[%d], cpu.D[%d], &_r); cpu.D[%d] = _r; cpu.cycles += 8; }' % (d, s, d))
            continue
        m=re.match(r'add\.l\s+d([0-7]),\s*\(a([0-7])\)$', op)
        if m:
            s,b=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _r; add_flags32(RD32(cpu.A[%d]), cpu.D[%d], &_r); WR32(cpu.A[%d], _r); cpu.cycles += 20; }' % (b, s, b))
            continue
        m=re.match(r'add\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint32_t _r; add_flags32(cpu.D[%d], RD32(cpu.A[%d] %s 0x%X), &_r); cpu.D[%d] = _r; cpu.cycles += 18; }' % (d, b, '-' if neg else '+', n, d))
            continue
        m=re.match(r'sub\.l\s+d([0-7]),\s*\(a([0-7])\)$', op)
        if m:
            s,b=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _r; sub_flags32(RD32(cpu.A[%d]), cpu.D[%d], &_r); WR32(cpu.A[%d], _r); cpu.cycles += 20; }' % (b, s, b))
            continue
        m=re.match(r'sub\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint32_t _r; sub_flags32(cpu.D[%d], RD32(cpu.A[%d] %s 0x%X), &_r); cpu.D[%d] = _r; cpu.cycles += 18; }' % (d, b, '-' if neg else '+', n, d))
            continue
        m=re.match(r'or\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16); d=int(m.group(2))
            out.append('  { uint32_t _r = cpu.D[%d] | 0x%X; cpu.D[%d] = _r; cpu.cycles += 16; or_flags32(_r); }' % (d, imm, d))
            continue
        m=re.match(r'or\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _r = cpu.D[%d] | cpu.D[%d]; cpu.D[%d] = _r; cpu.cycles += 8; or_flags32(_r); }' % (d, s, d))
            continue
        m=re.match(r'and\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16); d=int(m.group(2))
            out.append('  { uint32_t _r = cpu.D[%d] & 0x%X; cpu.D[%d] = _r; cpu.cycles += 16; and_flags32(_r); }' % (d, imm, d))
            continue
        m=re.match(r'neg\.l\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  { uint32_t _r; sub_flags32(0, cpu.D[%d], &_r); cpu.D[%d] = _r; cpu.cycles += 6; }' % (d, d))
            continue
        m=re.match(r'muls\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { int32_t _r = (int32_t)(int16_t)(cpu.D[%d] & 0xFFFF) * (int32_t)(int16_t)(cpu.D[%d] & 0xFFFF); cpu.D[%d] = (uint32_t)_r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r < 0) cpu.SR |= 0x0008; cpu.cycles += 38; }' % (s, d, d))
            continue
        m=re.match(r'mulu\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint32_t _r = (cpu.D[%d] & 0xFFFF) * RD16(cpu.A[%d] %s 0x%X); cpu.D[%d] = _r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r & 0x80000000) cpu.SR |= 0x0008; cpu.cycles += 38; }' % (d, b, '-' if neg else '+', n, d))
            continue
        m=re.match(r'mulu\.w\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _r = (cpu.D[%d] & 0xFFFF) * RD16(cpu.A[%d]); cpu.D[%d] = _r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r & 0x80000000) cpu.SR |= 0x0008; cpu.cycles += 38; }' % (d, a, d))
            continue
        m=re.match(r'adda\.l\s+d([0-7]),\s*a([0-7])$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  cpu.A[%d] += cpu.D[%d]; cpu.cycles += 8;' % (a, d))
            continue
        m=re.match(r'suba\.l\s+#\$([0-9a-fA-F]+),\s*a([0-7])$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] -= 0x%X; cpu.cycles += 16;' % (a, imm))
            continue
        m=re.match(r'suba\.w\s+d([0-7]),\s*a([0-7])$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  cpu.A[%d] -= (uint32_t)(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF); cpu.cycles += 8;' % (a, d))
            continue
        m=re.match(r'suba\.w\s+#\$([0-9a-fA-F]+),\s*a([0-7])$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            v=imm if imm<0x8000 else imm-0x10000
            out.append('  cpu.A[%d] -= (%d); cpu.cycles += 12;' % (a, v))
            continue
        m=re.match(r'adda\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*a([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); a=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  cpu.A[%d] += (uint32_t)(int32_t)(int16_t)RD16(0x%X); cpu.cycles += 12;' % (a, ea))
            continue
        m=re.match(r'cmpa\.w\s+a([0-7]),\s*a([0-7])$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.cycles += 6; cmpa_flags32(cpu.A[%d], (int32_t)(int16_t)(cpu.A[%d] & 0xFFFF)); }' % (a, s))
            continue
        m=re.match(r'cmpa\.l\s+a([0-7]),\s*a([0-7])$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.cycles += 6; cmpa_flags32(cpu.A[%d], (int32_t)cpu.A[%d]); }' % (a, s))
            continue
        m=re.match(r'unlk\s+a([0-7])$', op)
        if m:
            a=int(m.group(1))
            out.append('  { cpu.A[7] = cpu.A[%d]; cpu.A[%d] = RD32(cpu.A[7]); cpu.A[7] += 4; cpu.cycles += 12; }' % (a, a))
            continue
        m=re.match(r'cmpi\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { cpu.cycles += 16; cmp_flags8(RD8(0x%X), 0x%X); }' % (ea, imm))
            continue
        m=re.match(r'subq\.l\s+#\$([0-9a-fA-F]+),\s*a([0-7])$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] -= 0x%X; cpu.cycles += 8;' % (a, imm))
            continue
        m=re.match(r'tas\.b\s+(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint8_t _o = RD8(0x%X); WR8(0x%X, _o | 0x80); uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_o == 0) cpu.SR |= 0x0004; if (_o & 0x80) cpu.SR |= 0x0008; cpu.cycles += 18; }' % (ea, ea))
            continue
        m=re.match(r'addi\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint8_t _r; add_flags8(RD8(_ea), 0x%X, &_r); WR8(_ea, _r); cpu.cycles += 20; }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'subq\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16); d=int(m.group(2))
            out.append('  { uint32_t _r; sub_flags32(cpu.D[%d], 0x%X, &_r); cpu.D[%d] = _r; cpu.cycles += 8; }' % (d, imm, d))  # v35f_fix_20261206
            continue
        m=re.match(r'cmpi\.w\s+#\$([0-9a-fA-F]+),\s*\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; a=int(m.group(2))
            out.append('  { cpu.cycles += 12; cmp_flags16(RD16(cpu.A[%d]), 0x%X); }' % (a, imm))
            continue
        m=re.match(r'ori\.b\s+#\$([0-9a-fA-F]+),\s*ccr$', op)
        if m:
            imm=int(m.group(1),16)&0xFF
            out.append('  { uint16_t _lo = (cpu.SR & 0xFF) | (0x%X & 0x1F); cpu.SR = (cpu.SR & 0xFF00) | _lo; cpu.cycles += 20; }' % imm)
            continue
        m=re.match(r'addq\.w\s+#\$([0-9a-fA-F]+),\s*\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; a=int(m.group(2))
            out.append('  { uint16_t _r; add_flags16(RD16(cpu.A[%d]), 0x%X, &_r); WR16(cpu.A[%d], _r); cpu.cycles += 12; }' % (a, imm, a))
            continue
        m=re.match(r'tst\.w\s+\$([0-9a-fA-F]+)\.l$', op)
        if m:
            addr=int(m.group(1),16)&0xFFFFFF
            out.append('  { cpu.cycles += 16; tst_flags16(RD16(0x%X)); }' % addr)
            continue
        m=re.match(r'addq\.w\s+#\$([0-9a-fA-F]+),\s*a([0-7])$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] += 0x%X; cpu.cycles += 8;' % (a, imm))
            continue
        m=re.match(r'add\.w\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _r; add_flags16(RD16(_ea), cpu.D[%d] & 0xFFFF, &_r); WR16(_ea, _r); cpu.cycles += 16; }' % (b, '-' if neg else '+', n, s))
            continue
        m=re.match(r'addq\.l\s+#\$([0-9a-fA-F]+),\s*\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            out.append('  { uint32_t _r; add_flags32(RD32(cpu.A[%d]), 0x%X, &_r); WR32(cpu.A[%d], _r); cpu.cycles += 20; }' % (a, imm, a))
            continue
        m=re.match(r'addq\.l\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16); neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint32_t _r; add_flags32(RD32(_ea), 0x%X, &_r); WR32(_ea, _r); cpu.cycles += 24; }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'addq\.l\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16); neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint32_t _r; add_flags32(RD32(0x%X), 0x%X, &_r); WR32(0x%X, _r); cpu.cycles += 24; }' % (ea, imm, ea))
            continue
        m=re.match(r'addq\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16); d=int(m.group(2))
            out.append('  { uint32_t _r; add_flags32(cpu.D[%d], 0x%X, &_r); cpu.D[%d] = _r; cpu.cycles += 8; }' % (d, imm, d))  # v35f_fix_20261206
            continue
        m=re.match(r'subq\.w\s+#\$([0-9a-fA-F]+),\s*a([0-7])$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            out.append('  cpu.A[%d] -= 0x%X; cpu.cycles += 8;' % (a, imm))
            continue
        m=re.match(r'movep\.w\s+d([0-7]),\s*\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            d,n,b=int(m.group(1)),int(m.group(2),16),int(m.group(3))
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; WR8(cpu.A[%d] + 0x%X, (_v >> 8) & 0xFF); WR8(cpu.A[%d] + 0x%X + 2, _v & 0xFF); cpu.cycles += 16; move_flags16(_v); }' % (d, b, n, b, n))
            continue
        m=re.match(r'jmp\s+\$([0-9a-fA-F]+)\.l$', op)
        if m:
            ta=int(m.group(1),16)
            assert ta in names, 'jmp to unknown $%x' % ta
            if entry_of.get(names[ta])==e:  # v21_topalias_20261206 (self-head = loop)
                if cname(names[ta]) not in entry_cnames:
                    out.append('  goto %s;' % cname(names[ta]))
                else:
                    out.append('  cpu.cycles += 10; goto %s_top;' % cname(e))  # v35_cost_20261206
            else:
                out.append('  %s(); return;' % cname(names[ta]))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); neg2=m.group(4) is not None; n2=int(m.group(5),16)
            ea2=(0xFF0000+(0x10000-n2)) if neg2 or n2>=0x8000 else n2
            out.append('  { uint32_t _v = RD32(cpu.A[%d] %s 0x%X); WR32(0x%X, _v); cpu.cycles += 28; move_flags32(_v); }' % (b1, '-' if neg1 else '+', n1, ea2))
            continue
        m=re.match(r'move\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16); d=int(m.group(2))
            out.append('  { uint32_t _v = 0x%X; cpu.D[%d] = _v; cpu.cycles += 12; move_flags32(_v); }' % (imm, d))
            continue
        m=re.match(r'move\.l\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16); neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { WR32(cpu.A[%d] %s 0x%X, 0x%X); cpu.cycles += 24; move_flags32(0x%X); }' % (b, '-' if neg else '+', n, imm, imm))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\),\s*-\(a([0-7])\)$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); cpu.A[%d] -= 4; WR32(cpu.A[%d], _v); cpu.cycles += 20; move_flags32(_v); }' % (s, a, a))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); neg2=m.group(4) is not None; n2=int(m.group(5),16); b2=int(m.group(6))
            out.append('  { uint32_t _v = RD32(cpu.A[%d] %s 0x%X); WR32(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 28; move_flags32(_v); }' % (b1, '-' if neg1 else '+', n1, b2, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'move\.l\s+a([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _v = cpu.A[%d]; cpu.D[%d] = _v; cpu.cycles += 4; move_flags32(_v); }' % (s, d))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); neg2=m.group(4) is not None; n2=int(m.group(5),16)
            ea2=(0xFF0000+(0x10000-n2)) if neg2 or n2>=0x8000 else n2
            out.append('  { uint16_t _v = RD16(cpu.A[%d] %s 0x%X); WR16(0x%X, _v); cpu.cycles += 20; move_flags16(_v); }' % (b1, '-' if neg1 else '+', n1, ea2))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*-\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); a=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _v = RD16(0x%X); cpu.A[%d] -= 2; WR16(cpu.A[%d], _v); cpu.cycles += 8; move_flags16(_v); }' % (ea, a, a))
            continue
        m=re.match(r'move\.w\s+a([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _v = cpu.A[%d] & 0xFFFF; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 4; move_flags16(_v); }' % (s, d, d))
            continue
        m=re.match(r'move\.b\s+\(a([0-7])\)\+,\s*\(a([0-7])\)\+$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _v = RD8(cpu.A[%d]); cpu.A[%d] += 1; WR8(cpu.A[%d], _v); cpu.A[%d] += 1; cpu.cycles += 12; move_flags8(_v); }' % (s, s, a, a))
            continue
        m=re.match(r'move\.b\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            d,neg,n=int(m.group(1)),m.group(2) is not None,int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; WR8(0x%X, _v); cpu.cycles += 12; move_flags8(_v); }' % (d, ea))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*-\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); a=int(m.group(4))
            out.append('  { uint8_t _v = RD8(cpu.A[%d] %s 0x%X); cpu.A[%d] -= 1; WR8(cpu.A[%d], _v); cpu.cycles += 16; move_flags8(_v); }' % (b, '-' if neg else '+', n, a, a))
            continue
        m=re.match(r'cmpi\.b\s+#\$([0-9a-fA-F]+),\s*\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; a=int(m.group(2))
            out.append('  { cpu.cycles += 12; cmp_flags8(RD8(cpu.A[%d]), 0x%X); }' % (a, imm))
            continue
        m=re.match(r'movea\.l\s+d([0-7]),\s*a([0-7])$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  cpu.A[%d] = cpu.D[%d]; cpu.cycles += 4;' % (a, d))
            continue
        m=re.match(r'cmp\.b\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.cycles += 4; cmp_flags8(cpu.D[%d] & 0xFF, cpu.D[%d] & 0xFF); }' % (d, s))
            continue
        m=re.match(r'cmp\.b\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.cycles += 8; cmp_flags8(cpu.D[%d] & 0xFF, RD8(cpu.A[%d])); }' % (d, a))
            continue
        m=re.match(r'cmp\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.cycles += 6; cmp_flags32(cpu.D[%d], cpu.D[%d]); }' % (d, s))
            continue
        m=re.match(r'cmp\.l\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { cpu.cycles += 18; cmp_flags32(cpu.D[%d], RD32(0x%X)); }' % (d, ea))
            continue
        m=re.match(r'andi\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint8_t _r = RD8(_ea) & 0x%X; WR8(_ea, _r); cpu.cycles += 20; logic_flags8(_r); }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'andi\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) & 0x%X; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; and_flags16(_r); }' % (d, imm, d, d))
            continue
        m=re.match(r'bclr\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            dd,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint8_t _b = RD8(_ea); uint8_t _n = cpu.D[%d] & 7; if (_b & (1u<<_n)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; WR8(_ea, _b & ~(1u<<_n)); cpu.cycles += 16; }' % (b, '-' if neg else '+', n, dd))
            continue
        m=re.match(r'bclr\.l\s+#\$(\w+),\s*d([0-7])$', op)
        if m:
            bit=int(m.group(1),16)&31; d=int(m.group(2))
            out.append('  { if (cpu.D[%d] & (1u<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.D[%d] &= ~(1u<<%d); cpu.cycles += %d; }' % (d, bit, d, bit, (14 if bit>=16 else 12)))
            continue
        m=re.match(r'bclr\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _n = cpu.D[%d] & 31; if (cpu.D[%d] & (1u<<_n)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.D[%d] &= ~(1u<<_n); cpu.cycles += ((_n>=16) ? 14 : 12); }' % (s, d, d))
            continue
        m=re.match(r'bset(\.\w)?\s+#\$(\w+),\s*\(a([0-7])\)$', op)
        if m:
            bit=int(m.group(2),16)&7; a=int(m.group(3))
            out.append('  { uint8_t _b = RD8(cpu.A[%d]); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; WR8(cpu.A[%d], _b | (1<<%d)); cpu.cycles += 16; }' % (a, bit, a, bit))
            continue
        m=re.match(r'bchg(\.\w)?\s+#\$(\w+),\s*\(a([0-7])\)$', op)
        if m:
            bit=int(m.group(2),16)&7; a=int(m.group(3))
            out.append('  { uint8_t _b = RD8(cpu.A[%d]); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; WR8(cpu.A[%d], _b ^ (1<<%d)); cpu.cycles += 16; }' % (a, bit, a, bit))
            continue
        m=re.match(r'bclr(\.\w)?\s+#\$(\w+),\s*\(a([0-7])\)$', op)
        if m:
            bit=int(m.group(2),16)&7; a=int(m.group(3))
            out.append('  { uint8_t _b = RD8(cpu.A[%d]); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; WR8(cpu.A[%d], _b & ~(1<<%d)); cpu.cycles += 16; }' % (a, bit, a, bit))
            continue
        m=re.match(r'btst(\.\w)?\s+#\$(\w+),\s*\(a([0-7])\)$', op)
        if m:
            bit=int(m.group(2),16)&7; a=int(m.group(3))
            out.append('  { uint8_t _b = RD8(cpu.A[%d]); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.cycles += 12; }' % (a, bit))
            continue
        m=re.match(r'bset\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _n = cpu.D[%d] & 31; if (cpu.D[%d] & (1u<<_n)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.D[%d] |= (1u<<_n); cpu.cycles += ((_n>=16) ? 8 : 6); }' % (s, d, d))
            continue
        m=re.match(r'sub\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint8_t _r; sub_flags8(cpu.D[%d] & 0xFF, RD8(cpu.A[%d] %s 0x%X), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 12; }' % (d, b, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'sub\.b\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _r; sub_flags8(cpu.D[%d] & 0xFF, RD8(cpu.A[%d]), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 8; }' % (d, a, d, d))
            continue
        m=re.match(r'add\.l\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint32_t _r; add_flags32(RD32(_ea), cpu.D[%d], &_r); WR32(_ea, _r); cpu.cycles += 24; }' % (b, '-' if neg else '+', n, s))
            continue
        m=re.match(r'sub\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _r; sub_flags16(cpu.D[%d] & 0xFFFF, RD16(0x%X), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 12; }' % (d, ea, d, d))
            continue
        m=re.match(r'eor\.w\s+d([0-7]),\s*\(a([0-7])\)$', op)
        if m:
            s,b=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r = RD16(cpu.A[%d]) ^ (cpu.D[%d] & 0xFFFF); WR16(cpu.A[%d], _r); cpu.cycles += 12; eor_flags16(_r); }' % (b, s, b))
            continue
        m=re.match(r'or\.w\s+d([0-7]),\s*\(a([0-7])\)$', op)  # v17_alu_20261206 (island 0x15a36)
        if m:
            s,b=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r = RD16(cpu.A[%d]) | (cpu.D[%d] & 0xFFFF); WR16(cpu.A[%d], _r); cpu.cycles += 12; or_flags16(_r); }' % (b, s, b))
            continue
        m=re.match(r'eor\.w\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _r = RD16(_ea) ^ (cpu.D[%d] & 0xFFFF); WR16(_ea, _r); cpu.cycles += 16; eor_flags16(_r); }' % (b, '-' if neg else '+', n, s))
            continue
        m=re.match(r'movep\.w\s+\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            n,b,d=int(m.group(1),16),int(m.group(2)),int(m.group(3))
            out.append('  { uint16_t _v = (RD8(cpu.A[%d] + 0x%X) << 8) | RD8(cpu.A[%d] + 0x%X + 2); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 16; move_flags16(_v); }' % (b, n, b, n, d, d))
            continue
        m=re.match(r'and\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) & (cpu.D[%d] & 0xFFFF); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 4; and_flags16(_r); }' % (d, s, d, d))
            continue
        m=re.match(r'or\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) | (cpu.D[%d] & 0xFFFF); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 4; or_flags16(_r); }' % (d, s, d, d))
            continue
        m=re.match(r'and\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _r = cpu.D[%d] & cpu.D[%d]; cpu.D[%d] = _r; cpu.cycles += 8; and_flags32(_r); }' % (d, s, d))
            continue
        m=re.match(r'eor\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _r = cpu.D[%d] ^ cpu.D[%d]; cpu.D[%d] = _r; cpu.cycles += 8; eor_flags32(_r); }' % (d, s, d))
            continue
        m=re.match(r'muls\.w\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { int16_t _s = (int16_t)RD16(cpu.A[%d]); cpu.A[%d] += 2; int32_t _r = (int32_t)(int16_t)(cpu.D[%d] & 0xFFFF) * (int32_t)_s; cpu.D[%d] = (uint32_t)_r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r < 0) cpu.SR |= 0x0008; cpu.cycles += 38; }' % (a, a, d, d))
            continue
        m=re.match(r'roxr\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16)&7; d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; uint8_t _x = (cpu.SR & 0x10) ? 1 : 0; uint8_t _c = 0; for (int _i = 0; _i < %d; _i++) { _c = _v & 1; _v = (_v >> 1) | (_x << 7); _x = _c; } cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; cpu.SR &= ~0x001F; if (_c) cpu.SR |= 0x0011; if ((int8_t)_v < 0) cpu.SR |= 0x0008; if (_v == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, d, d, cnt))
            continue
        m=re.match(r'move\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            b,x,L,d=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _v = RD16(cpu.A[%d] + %s); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 14; move_flags16(_v); }' % (b, ix, d, d))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; d=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _v = RD16(cpu.A[%d] + %s %s 0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 14; move_flags16(_v); }' % (b, ix, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'movea\.l\s+\(a([0-7]),d([0-7])(\.l)?\),\s*a([0-7])$', op)
        if m:
            b,x,L,a=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  cpu.A[%d] = RD32(cpu.A[%d] + %s); cpu.cycles += 18;' % (a, b, ix))
            continue
        m=re.match(r'movea\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*a([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; a=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  cpu.A[%d] = RD32(cpu.A[%d] + %s %s 0x%X); cpu.cycles += 18;' % (a, b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.b\s+\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            b,x,L,d=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint8_t _v = RD8(cpu.A[%d] + %s); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; cpu.cycles += 14; move_flags8(_v); }' % (b, ix, d, d))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; d=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint8_t _v = RD8(cpu.A[%d] + %s %s 0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; cpu.cycles += 14; move_flags8(_v); }' % (b, ix, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'cmp\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            b,x,L,d=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { cpu.cycles += 14; cmp_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d] + %s)); }' % (d, b, ix))
            continue
        m=re.match(r'cmp\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; d=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { cpu.cycles += 14; cmp_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d] + %s %s 0x%X)); }' % (d, b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'lea\.l\s+\(a([0-7]),d([0-7])(\.l)?\),\s*a([0-7])$', op)
        if m:
            b,x,L,a=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  cpu.A[%d] = cpu.A[%d] + %s; cpu.cycles += 12;' % (a, b, ix))
            continue
        m=re.match(r'lea\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*a([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; a=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  cpu.A[%d] = cpu.A[%d] + %s %s 0x%X; cpu.cycles += 12;' % (a, b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'clr\.b\s+\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            b,x,L=int(m.group(1)),int(m.group(2)),m.group(3) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  WR8(cpu.A[%d] + %s, 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 14;' % (b, ix))
            continue
        m=re.match(r'clr\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  WR8(cpu.A[%d] + %s %s 0x%X, 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 14;' % (b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'tst\.l\s+\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            b,x,L=int(m.group(1)),int(m.group(2)),m.group(3) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { cpu.cycles += 18; tst_flags32(RD32(cpu.A[%d] + %s)); }' % (b, ix))
            continue
        m=re.match(r'tst\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { cpu.cycles += 18; tst_flags32(RD32(cpu.A[%d] + %s %s 0x%X)); }' % (b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'tst\.b\s+\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            b,x,L=int(m.group(1)),int(m.group(2)),m.group(3) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { cpu.cycles += 14; tst_flags8(RD8(cpu.A[%d] + %s)); }' % (b, ix))
            continue
        m=re.match(r'tst\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { cpu.cycles += 14; tst_flags8(RD8(cpu.A[%d] + %s %s 0x%X)); }' % (b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'add\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            b,x,L,d=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _r; add_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d] + %s), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 14; }' % (d, b, ix, d, d))
            continue
        m=re.match(r'add\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; d=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _r; add_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d] + %s %s 0x%X), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 14; }' % (d, b, ix, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'mulu\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            b,x,L,d=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _r = (cpu.D[%d] & 0xFFFF) * RD16(cpu.A[%d] + %s); cpu.D[%d] = _r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r & 0x80000000) cpu.SR |= 0x0008; cpu.cycles += 38; }' % (d, b, ix, d))
            continue
        m=re.match(r'sub\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            b,x,L,d=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _r; sub_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d] + %s), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 14; }' % (d, b, ix, d, d))
            continue
        m=re.match(r'move\.l\s+\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            b,x,L,d=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = RD32(cpu.A[%d] + %s); cpu.D[%d] = _v; cpu.cycles += 18; move_flags32(_v); }' % (b, ix, d))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; d=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = RD32(cpu.A[%d] + %s %s 0x%X); cpu.D[%d] = _v; cpu.cycles += 18; move_flags32(_v); }' % (b, ix, '-' if neg else '+', n, d))
            continue
        m=re.match(r'adda\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*a([0-7])$', op)
        if m:
            b,x,L,a=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  cpu.A[%d] += (uint32_t)(int32_t)(int16_t)RD16(cpu.A[%d] + %s); cpu.cycles += 16;' % (a, b, ix))
            continue
        m=re.match(r'or\.b\s+\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            b,x,L,d=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint8_t _r = (cpu.D[%d] & 0xFF) | RD8(cpu.A[%d] + %s); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 14; logic_flags8(_r); }' % (d, b, ix, d, d))
            continue
        m=re.match(r'or\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            b,x,L,d=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) | RD16(cpu.A[%d] + %s); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 14; or_flags16(_r); }' % (d, b, ix, d, d))
            continue
        m=re.match(r'(btst|bset|bchg|bclr)(\.\w)?\s+#\$(\w+),\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            how,bit,b,x,L=m.group(1),int(m.group(3),16)&7,int(m.group(4)),int(m.group(5)),m.group(6) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            ea='cpu.A[%d] + %s' % (b, ix)
            if how=='btst':
                out.append('  { uint8_t _b = RD8(%s); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.cycles += 18; }' % (ea, bit))
            else:
                upd='_b | (1<<%d)' % bit if how=='bset' else ('_b ^ (1<<%d)' % bit if how=='bchg' else '_b & ~(1<<%d)' % bit)
                out.append('  { uint8_t _b = RD8(%s); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; WR8(%s, %s); cpu.cycles += 22; }' % (ea, bit, ea, upd))
            continue
        m=re.match(r'(btst|bset|bchg|bclr)(\.\w)?\s+#\$(\w+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            how,bit,neg,n,b,x,L=m.group(1),int(m.group(3),16)&7,m.group(4) is not None,int(m.group(5),16),int(m.group(6)),int(m.group(7)),m.group(8) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            ea='cpu.A[%d] + %s %s 0x%X' % (b, ix, '-' if neg else '+', n)
            if how=='btst':
                out.append('  { uint8_t _b = RD8(%s); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.cycles += 18; }' % (ea, bit))
            else:
                upd='_b | (1<<%d)' % bit if how=='bset' else ('_b ^ (1<<%d)' % bit if how=='bchg' else '_b & ~(1<<%d)' % bit)
                out.append('  { uint8_t _b = RD8(%s); if (_b & (1<<%d)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; WR8(%s, %s); cpu.cycles += 22; }' % (ea, bit, ea, upd))
            continue
        m=re.match(r'(btst|bset|bchg|bclr)\s+d([0-7]),\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            how,dd,b,x,L=m.group(1),int(m.group(2)),int(m.group(3)),int(m.group(4)),m.group(5) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            ea='cpu.A[%d] + %s' % (b, ix)
            out.append('  { uint8_t _b = RD8(%s); uint8_t _n = cpu.D[%d] & 7; if (_b & (1u<<_n)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004;' % (ea, dd))
            if how=='bset': out.append('   WR8(%s, _b | (1u<<_n)); cpu.cycles += 18; }' % ea)
            elif how=='bchg': out.append('   WR8(%s, _b ^ (1u<<_n)); cpu.cycles += 18; }' % ea)
            elif how=='bclr': out.append('   WR8(%s, _b & ~(1u<<_n)); cpu.cycles += 18; }' % ea)
            else: out.append('   cpu.cycles += 14; }')
            continue
        m=re.match(r'(btst|bset|bchg|bclr)\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            how,dd,neg,n,b,x,L=m.group(1),int(m.group(2)),m.group(3) is not None,int(m.group(4),16),int(m.group(5)),int(m.group(6)),m.group(7) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            ea='cpu.A[%d] + %s %s 0x%X' % (b, ix, '-' if neg else '+', n)
            out.append('  { uint8_t _b = RD8(%s); uint8_t _n = cpu.D[%d] & 7; if (_b & (1u<<_n)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004;' % (ea, dd))
            if how=='bset': out.append('   WR8(%s, _b | (1u<<_n)); cpu.cycles += 18; }' % ea)
            elif how=='bchg': out.append('   WR8(%s, _b ^ (1u<<_n)); cpu.cycles += 18; }' % ea)
            elif how=='bclr': out.append('   WR8(%s, _b & ~(1u<<_n)); cpu.cycles += 18; }' % ea)
            else: out.append('   cpu.cycles += 14; }')
            continue
        m=re.match(r'move\.l\s+\(a([0-7]),d([0-7])(\.l)?\),\s*-\(a([0-7])\)$', op)
        if m:
            b,x,L,a=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = RD32(cpu.A[%d] + %s); cpu.A[%d] -= 4; WR32(cpu.A[%d], _v); cpu.cycles += 26; move_flags32(_v); }' % (b, ix, a, a))
            continue
        m=re.match(r'move\.l\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            d,neg,n,b,x,L=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4)),int(m.group(5)),m.group(6) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = cpu.D[%d]; WR32(cpu.A[%d] + %s %s 0x%X, _v); cpu.cycles += 18; move_flags32(_v); }' % (d, b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            b,x,L,neg,n,b2=int(m.group(1)),int(m.group(2)),m.group(3) is not None,m.group(4) is not None,int(m.group(5),16),int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _v = RD16(cpu.A[%d] + %s); WR16(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 12; move_flags16(_v); }' % (b, ix, b2, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); x1=int(m.group(4)); L1=m.group(5) is not None; neg2=m.group(6) is not None; n2=int(m.group(7),16); b2=int(m.group(8))
            ix='(int32_t)cpu.D[%d]' % x1 if L1 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x1
            out.append('  { uint8_t _v = RD8(cpu.A[%d] + %s %s 0x%X); WR8(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 22; move_flags8(_v); }' % (b1, ix, '-' if neg1 else '+', n1, b2, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            d,b,x,L=int(m.group(1)),int(m.group(2)),int(m.group(3)),m.group(4) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; WR16(cpu.A[%d] + %s, _v); cpu.cycles += 14; move_flags16(_v); }' % (d, b, ix))
            continue
        m=re.match(r'move\.b\s+\(a([0-7]),d([0-7])(\.l)?\),\s*(-)?\$([0-9a-fA-F]+)?\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            b1=int(m.group(1)); x1=int(m.group(2)); L1=m.group(3) is not None; neg2=m.group(4) is not None; n2=m.group(5); b2=int(m.group(6)); x2=int(m.group(7)); L2=m.group(8) is not None
            ix1='(int32_t)cpu.D[%d]' % x1 if L1 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x1
            ix2='(int32_t)cpu.D[%d]' % x2 if L2 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x2
            ea2='cpu.A[%d] + %s' % (b2, ix2) if n2 is None else 'cpu.A[%d] + %s %s 0x%X' % (b2, ix2, '-' if neg2 else '+', int(n2,16))
            out.append('  { uint8_t _v = RD8(cpu.A[%d] + %s); WR8(%s, _v); cpu.cycles += 24; move_flags8(_v); }' % (b1, ix1, ea2))
            continue
        m=re.match(r'move\.b\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            d,neg,n,b,x,L=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4)),int(m.group(5)),m.group(6) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; WR8(cpu.A[%d] + %s %s 0x%X, _v); cpu.cycles += 14; move_flags8(_v); }' % (d, b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); neg2=m.group(4) is not None; n2=int(m.group(5),16); b2=int(m.group(6)); x2=int(m.group(7)); L2=m.group(8) is not None
            ix='(int32_t)cpu.D[%d]' % x2 if L2 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x2
            out.append('  { uint16_t _v = RD16(cpu.A[%d] %s 0x%X); WR16(cpu.A[%d] + %s %s 0x%X, _v); cpu.cycles += 22; move_flags16(_v); }' % (b1, '-' if neg1 else '+', n1, b2, ix, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); x1=int(m.group(4)); L1=m.group(5) is not None; neg2=m.group(6) is not None; n2=int(m.group(7),16); b2=int(m.group(8))
            ix='(int32_t)cpu.D[%d]' % x1 if L1 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x1
            out.append('  { uint16_t _v = RD16(cpu.A[%d] + %s %s 0x%X); WR16(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 12; move_flags16(_v); }' % (b1, ix, '-' if neg1 else '+', n1, b2, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*-\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; a=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = RD32(cpu.A[%d] + %s %s 0x%X); cpu.A[%d] -= 4; WR32(cpu.A[%d], _v); cpu.cycles += 26; move_flags32(_v); }' % (b, ix, '-' if neg else '+', n, a, a))
            continue
        m=re.match(r'cmpi\.b\s+#\$([0-9a-fA-F]+),\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; b=int(m.group(2)); x=int(m.group(3)); L=m.group(4) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { cpu.cycles += 18; cmp_flags8(RD8(cpu.A[%d] + %s), 0x%X); }' % (b, ix, imm))
            continue
        m=re.match(r'cmpi\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4)); x=int(m.group(5)); L=m.group(6) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { cpu.cycles += 18; cmp_flags8(RD8(cpu.A[%d] + %s %s 0x%X), 0x%X); }' % (b, ix, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'move\.l\s+\(a([0-7]),d([0-7])(\.l)?\),\s*\(a([0-7])\)$', op)
        if m:
            b,x,L,a=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = RD32(cpu.A[%d] + %s); WR32(cpu.A[%d], _v); cpu.cycles += 26; move_flags32(_v); }' % (b, ix, a))
            continue
        m=re.match(r'move\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*\(a([0-7])\)$', op)  # v12_idxload_20261206 (island 0x12efc)
        if m:
            b,x,L,a=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _v = RD16(cpu.A[%d] + %s); WR16(cpu.A[%d], _v); cpu.cycles += 18; move_flags16(_v); }' % (b, ix, a))
            continue
        m=re.match(r'move\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*\(a([0-7])\)\+$', op)
        if m:
            b,x,L,a=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _v = RD16(cpu.A[%d] + %s); WR16(cpu.A[%d], _v); cpu.A[%d] += 2; cpu.cycles += 18; move_flags16(_v); }' % (b, ix, a, a))
            continue
        m=re.match(r'move\.b\s+\(a([0-7]),d([0-7])(\.l)?\),\s*\(a([0-7])\)\+$', op)
        if m:
            b,x,L,a=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint8_t _v = RD8(cpu.A[%d] + %s); WR8(cpu.A[%d], _v); cpu.A[%d] += 1; cpu.cycles += 16; move_flags8(_v); }' % (b, ix, a, a))
            continue
        m=re.match(r'cmp\.b\s+\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            b,x,L,d=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { cpu.cycles += 14; cmp_flags8(cpu.D[%d] & 0xFF, RD8(cpu.A[%d] + %s)); }' % (d, b, ix))
            continue
        m=re.match(r'cmp\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; d=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { cpu.cycles += 14; cmp_flags8(cpu.D[%d] & 0xFF, RD8(cpu.A[%d] + %s %s 0x%X)); }' % (d, b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.l\s+\(a([0-7]),d([0-7])(\.l)?\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            b,x,L,neg,n,b2=int(m.group(1)),int(m.group(2)),m.group(3) is not None,m.group(4) is not None,int(m.group(5),16),int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = RD32(cpu.A[%d] + %s); WR32(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 30; move_flags32(_v); }' % (b, ix, b2, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\),\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            s,b,x,L=int(m.group(1)),int(m.group(2)),int(m.group(3)),m.group(4) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); WR32(cpu.A[%d] + %s, _v); cpu.cycles += 26; move_flags32(_v); }' % (s, b, ix))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; a=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint8_t _v = RD8(cpu.A[%d] + %s %s 0x%X); WR8(cpu.A[%d], _v); cpu.cycles += 18; move_flags8(_v); }' % (b, ix, '-' if neg else '+', n, a))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); x1=int(m.group(4)); L1=m.group(5) is not None; neg2=m.group(6) is not None; n2=int(m.group(7),16)
            ix='(int32_t)cpu.D[%d]' % x1 if L1 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x1
            ea2=(0xFF0000+(0x10000-n2)) if neg2 or n2>=0x8000 else n2
            out.append('  { uint16_t _v = RD16(cpu.A[%d] + %s %s 0x%X); WR16(0x%X, _v); cpu.cycles += 22; move_flags16(_v); }' % (b1, ix, '-' if neg1 else '+', n1, ea2))
            continue
        m=re.match(r'move\.b\s+d([0-7]),\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            d,b,x,L=int(m.group(1)),int(m.group(2)),int(m.group(3)),m.group(4) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; WR8(cpu.A[%d] + %s, _v); cpu.cycles += 14; move_flags8(_v); }' % (d, b, ix))
            continue
        m=re.match(r'move\.b\s+\$([0-9a-fA-F]+)\.l,\s*d([0-7])$', op)
        if m:
            addr=int(m.group(1),16)&0xFFFFFF; d=int(m.group(2))
            out.append('  { uint8_t _v = RD8(0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; cpu.cycles += 16; move_flags8(_v); }' % (addr, d, d))  # v35i_fix_20261206 (oracle IO-read base 16 + flush)
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\.w,\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); neg2=m.group(3) is not None; n2=int(m.group(4),16); b2=int(m.group(5))
            ea1=(0xFF0000+(0x10000-n1)) if neg1 or n1>=0x8000 else n1
            out.append('  { uint32_t _v = RD32(0x%X); WR32(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 28; move_flags32(_v); }' % (ea1, b2, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'neg\.b\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  { uint8_t _r; sub_flags8(0, cpu.D[%d] & 0xFF, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 4; }' % (d, d, d))
            continue
        m=re.match(r'mulu\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint32_t _r = (cpu.D[%d] & 0xFFFF) * RD16(0x%X); cpu.D[%d] = _r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r & 0x80000000) cpu.SR |= 0x0008; cpu.cycles += 38; }' % (d, ea, d))
            continue
        m=re.match(r'cmpi\.w\s+#\$([0-9a-fA-F]+),\s*\$([0-9a-fA-F]+)\.l$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; addr=int(m.group(2),16)&0xFFFFFF
            out.append('  { cpu.cycles += 20; cmp_flags16(RD16(0x%X), 0x%X); }' % (addr, imm))
            continue
        m=re.match(r'move\.w\s+a([0-7]),\s*\(a([0-7])\)$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _v = cpu.A[%d] & 0xFFFF; WR16(cpu.A[%d], _v); cpu.cycles += 8; move_flags16(_v); }' % (s, a))
            continue
        m=re.match(r'move\.l\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            imm=int(m.group(1),16); neg=m.group(2) is not None; n=int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { WR32(0x%X, 0x%X); cpu.cycles += 24; move_flags32(0x%X); }' % (ea, imm, imm))
            continue
        m=re.match(r'cmpi\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16); d=int(m.group(2))
            out.append('  { cpu.cycles += 14; cmp_flags32(cpu.D[%d], 0x%X); }' % (d, imm))
            continue
        m=re.match(r'neg\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _r; sub_flags16(0, RD16(_ea), &_r); WR16(_ea, _r); cpu.cycles += 16; }' % (b, '-' if neg else '+', n))
            continue
        m=re.match(r'add\.l\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _r; add_flags32(cpu.D[%d], RD32(cpu.A[%d]), &_r); cpu.D[%d] = _r; cpu.A[%d] += 4; cpu.cycles += 14; }' % (d, a, d, a))
            continue
        m=re.match(r'roxl\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16)&63; d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; uint16_t _x = (cpu.SR & 0x10) ? 1 : 0; uint16_t _c = 0; for (int _i = 0; _i < %d; _i++) { _c = (_v >> 15) & 1; _v = ((_v << 1) & 0xFFFF) | _x; _x = _c; } cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.SR &= ~0x001F; if (_c) cpu.SR |= 0x0011; if ((int16_t)_v < 0) cpu.SR |= 0x0008; if (_v == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, d, d, cnt))
            continue
        m=re.match(r'movea\.w\s+d([0-7]),\s*a([0-7])$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  cpu.A[%d] = (uint32_t)(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF); cpu.cycles += 4;' % (a, d))
            continue
        m=re.match(r'movea\.w\s+\(a([0-7])\),\s*a([0-7])$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  cpu.A[%d] = (uint32_t)(int32_t)(int16_t)RD16(cpu.A[%d]); cpu.cycles += 8;' % (a, s))
            continue
        m=re.match(r'move\.w\s+\(a([0-7])\)\+,\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); cpu.A[%d] += 2; WR16(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 12; move_flags16(_v); }' % (s, s, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); WR32(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 24; move_flags32(_v); }' % (s, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.l\s+\$([0-9a-fA-F]+)\.l,\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            addr=int(m.group(1),16)&0xFFFFFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _v = RD32(0x%X); WR32(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 32; move_flags32(_v); }' % (addr, b, '-' if neg else '+', n))
            continue
        m=re.match(r'sub\.l\s+a([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _r; sub_flags32(cpu.D[%d], cpu.A[%d], &_r); cpu.D[%d] = _r; cpu.cycles += 8; }' % (d, s, d))
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*\(a([0-7])\)\+$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; WR16(cpu.A[%d], _v); cpu.A[%d] += 2; cpu.cycles += 8; move_flags16(_v); }' % (d, a, a))
            continue
        m=re.match(r'lsl\.w\s+\(a([0-7])\)$', op)
        if m:
            a=int(m.group(1))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); uint32_t _c = (_v >> 15) & 1; uint16_t _r = (_v << 1) & 0xFFFF; WR16(cpu.A[%d], _r); cpu.SR &= ~0x001F; if (_c) cpu.SR |= 0x0011; if ((int16_t)_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += 12; }' % (a, a))
            continue
        m=re.match(r'lsl\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _v = RD16(_ea); uint32_t _c = (_v >> 15) & 1; uint16_t _r = (_v << 1) & 0xFFFF; WR16(_ea, _r); cpu.SR &= ~0x001F; if (_c) cpu.SR |= 0x0011; if ((int16_t)_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += 16; }' % (b, '-' if neg else '+', n))
            continue
        m=re.match(r'asr\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _v = RD16(_ea); uint32_t _c = _v & 1; uint16_t _r = (uint16_t)((int16_t)_v >> 1); WR16(_ea, _r); cpu.SR &= ~0x001F; if (_c) cpu.SR |= 0x0011; if ((int16_t)_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += 16; }' % (b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\)\+,\s*\(a([0-7])\)$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); cpu.A[%d] += 4; WR32(cpu.A[%d], _v); cpu.cycles += 20; move_flags32(_v); }' % (s, s, a))
            continue
        m=re.match(r'eor\.w\s+d([0-7]),\s*\(a([0-7])\)\+$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) ^ RD16(cpu.A[%d]); WR16(cpu.A[%d], _r); cpu.A[%d] += 2; cpu.cycles += 12; eor_flags16(_r); }' % (d, a, a, a))
            continue
        m=re.match(r'cmp\.b\s+\(a([0-7])\)\+,\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.cycles += 8; cmp_flags8(cpu.D[%d] & 0xFF, RD8(cpu.A[%d])); cpu.A[%d] += 1; }' % (d, a, a))
            continue
        m=re.match(r'sub\.b\s+d([0-7]),\s*-\(a([0-7])\)$', op)  # v17_alu_20261206 (island 0x15a38)
        if m:
            s,b=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.A[%d] -= 1; uint8_t _r; sub_flags8(RD8(cpu.A[%d]), cpu.D[%d] & 0xFF, &_r); WR8(cpu.A[%d], _r); cpu.cycles += 14; }' % (b, b, s, b))
            continue
        m=re.match(r'sub\.b\s+d([0-7]),\s*\(a([0-7])\)\+$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _r; sub_flags8(RD8(cpu.A[%d]), cpu.D[%d] & 0xFF, &_r); WR8(cpu.A[%d], _r); cpu.A[%d] += 1; cpu.cycles += 12; }' % (a, d, a, a))
            continue
        m=re.match(r'add\.b\s+d([0-7]),\s*\(a([0-7])\)\+$', op)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _r; add_flags8(RD8(cpu.A[%d]), cpu.D[%d] & 0xFF, &_r); WR8(cpu.A[%d], _r); cpu.A[%d] += 1; cpu.cycles += 12; }' % (a, d, a, a))
            continue
        m=re.match(r'sub\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; d=int(m.group(2))
            out.append('  { uint8_t _r; sub_flags8(cpu.D[%d] & 0xFF, 0x%X, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 8; }' % (d, imm, d, d))
            continue
        m=re.match(r'add\.l\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _r; add_flags32(cpu.D[%d], RD32(cpu.A[%d]), &_r); cpu.D[%d] = _r; cpu.cycles += 14; }' % (d, a, d))
            continue
        m=re.match(r'add\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16); d=int(m.group(2))
            out.append('  { uint32_t _r; add_flags32(cpu.D[%d], 0x%X, &_r); cpu.D[%d] = _r; cpu.cycles += 16; }' % (d, imm, d))
            continue
        m=re.match(r'sub\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16); d=int(m.group(2))
            out.append('  { uint32_t _r; sub_flags32(cpu.D[%d], 0x%X, &_r); cpu.D[%d] = _r; cpu.cycles += 16; }' % (d, imm, d))
            continue
        m=re.match(r'add\.w\s+a([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r; add_flags16(cpu.D[%d] & 0xFFFF, cpu.A[%d] & 0xFFFF, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 4; }' % (d, s, d, d))
            continue
        m=re.match(r'add\.w\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a,d=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _r; add_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d]), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; }' % (d, a, d, d))
            continue
        m=re.match(r'or\.l\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint32_t _r = cpu.D[%d] | RD32(0x%X); cpu.D[%d] = _r; cpu.cycles += 18; or_flags32(_r); }' % (d, ea, d))
            continue
        m=re.match(r'not\.b\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  { uint8_t _r = (~cpu.D[%d]) & 0xFF; cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r & 0x80) cpu.SR |= 0x0008; cpu.cycles += 4; }' % (d, d, d))
            continue
        m=re.match(r'not\.l\s+d([0-7])$', op)
        if m:
            d=int(m.group(1))
            out.append('  { uint32_t _r = ~cpu.D[%d]; cpu.D[%d] = _r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r & 0x80000000) cpu.SR |= 0x0008; cpu.cycles += 6; }' % (d, d))
            continue
        m=re.match(r'not\.b\s+(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint8_t _r = (~RD8(0x%X)) & 0xFF; WR8(0x%X, _r); uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r & 0x80) cpu.SR |= 0x0008; cpu.cycles += 16; }' % (ea, ea))
            continue
        m=re.match(r'andi\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; d=int(m.group(2))
            out.append('  { uint8_t _r = (cpu.D[%d] & 0xFF) & 0x%X; cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 8; logic_flags8(_r); }' % (d, imm, d, d))
            continue
        m=re.match(r'andi\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _r = RD16(_ea) & 0x%X; WR16(_ea, _r); cpu.cycles += 20; and_flags16(_r); }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'and\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            b,x,L,d=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) & RD16(cpu.A[%d] + %s); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 14; and_flags16(_r); }' % (d, b, ix, d, d))
            continue
        m=re.match(r'move\.w\s+\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); WR16(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 12; move_flags16(_v); }' % (s, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\)\+,\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); cpu.A[%d] += 4; WR32(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 24; move_flags32(_v); }' % (s, s, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*-\(a([0-7])\)$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); b2=int(m.group(4))
            out.append('  { uint32_t _v = RD32(cpu.A[%d] %s 0x%X); cpu.A[%d] -= 4; WR32(cpu.A[%d], _v); cpu.cycles += 24; move_flags32(_v); }' % (b1, '-' if neg1 else '+', n1, b2, b2))
            continue
        m=re.match(r'move\.w\s+\(a([0-7])\)\+,\s*-\(a([0-7])\)$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); cpu.A[%d] += 2; cpu.A[%d] -= 2; WR16(cpu.A[%d], _v); cpu.cycles += 8; move_flags16(_v); }' % (s, s, a, a))
            continue
        m=re.match(r'tst\.b\s+\$([0-9a-fA-F]+)\.l$', op)
        if m:
            addr=int(m.group(1),16)&0xFFFFFF
            out.append('  { cpu.cycles += 16; tst_flags8(RD8(0x%X)); }' % addr)
            continue
        m=re.match(r'tst\.b\s+\(a([0-7])\)\+$', op)
        if m:
            a=int(m.group(1))
            out.append('  { cpu.cycles += 8; tst_flags8(RD8(cpu.A[%d])); cpu.A[%d] += 1; }' % (a, a))
            continue
        m=re.match(r'move\.b\s+\(a([0-7])\),\s*\(a([0-7])\)$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _v = RD8(cpu.A[%d]); WR8(cpu.A[%d], _v); cpu.cycles += 12; move_flags8(_v); }' % (s, a))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); a=int(m.group(4))
            out.append('  { uint8_t _v = RD8(cpu.A[%d] %s 0x%X); WR8(cpu.A[%d], _v); cpu.cycles += 16; move_flags8(_v); }' % (b, '-' if neg else '+', n, a))
            continue
        m=re.match(r'move\.b\s+\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint8_t _v = RD8(cpu.A[%d]); WR8(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 16; move_flags8(_v); }' % (s, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.b\s+\(a([0-7]),d([0-7])(\.l)?\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            b1,x1,L1,neg,n,b2=int(m.group(1)),int(m.group(2)),m.group(3) is not None,m.group(4) is not None,int(m.group(5),16),int(m.group(6))
            ix1='(int32_t)cpu.D[%d]' % x1 if L1 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x1
            out.append('  { uint8_t _v = RD8(cpu.A[%d] + %s); WR8(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 22; move_flags8(_v); }' % (b1, ix1, b2, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); x1=int(m.group(4)); L1=m.group(5) is not None; b2=int(m.group(6)); x2=int(m.group(7)); L2=m.group(8) is not None
            ix1='(int32_t)cpu.D[%d]' % x1 if L1 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x1
            ix2='(int32_t)cpu.D[%d]' % x2 if L2 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x2
            out.append('  { uint8_t _v = RD8(cpu.A[%d] + %s %s 0x%X); WR8(cpu.A[%d] + %s, _v); cpu.cycles += 24; move_flags8(_v); }' % (b1, ix1, '-' if neg1 else '+', n1, b2, ix2))
            continue
        m=re.match(r'move\.b\s+\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            s,neg,n,b,x,L=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4)),int(m.group(5)),m.group(6) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint8_t _v = RD8(cpu.A[%d]); WR8(cpu.A[%d] + %s %s 0x%X, _v); cpu.cycles += 18; move_flags8(_v); }' % (s, b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); x1=int(m.group(4)); L1=m.group(5) is not None; neg2=m.group(6) is not None; n2=int(m.group(7),16); b2=int(m.group(8)); x2=int(m.group(9)); L2=m.group(10) is not None
            ix1='(int32_t)cpu.D[%d]' % x1 if L1 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x1
            ix2='(int32_t)cpu.D[%d]' % x2 if L2 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x2
            out.append('  { uint8_t _v = RD8(cpu.A[%d] + %s %s 0x%X); WR8(cpu.A[%d] + %s %s 0x%X, _v); cpu.cycles += 24; move_flags8(_v); }' % (b1, ix1, '-' if neg1 else '+', n1, b2, ix2, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'move\.w\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            d,neg,n,b,x,L=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4)),int(m.group(5)),m.group(6) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; WR16(cpu.A[%d] + %s %s 0x%X, _v); cpu.cycles += 14; move_flags16(_v); }' % (d, b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); x1=int(m.group(4)); L1=m.group(5) is not None; neg2=m.group(6) is not None; n2=int(m.group(7),16); b2=int(m.group(8)); x2=int(m.group(9)); L2=m.group(10) is not None
            ix1='(int32_t)cpu.D[%d]' % x1 if L1 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x1
            ix2='(int32_t)cpu.D[%d]' % x2 if L2 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x2
            out.append('  { uint16_t _v = RD16(cpu.A[%d] + %s %s 0x%X); WR16(cpu.A[%d] + %s %s 0x%X, _v); cpu.cycles += 24; move_flags16(_v); }' % (b1, ix1, '-' if neg1 else '+', n1, b2, ix2, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; a=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = RD32(cpu.A[%d] + %s %s 0x%X); WR32(cpu.A[%d], _v); cpu.cycles += 26; move_flags32(_v); }' % (b, ix, '-' if neg else '+', n, a))
            continue
        m=re.match(r'move\.l\s+a([0-7]),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            s,neg,n,b,x,L=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4)),int(m.group(5)),m.group(6) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = cpu.A[%d]; WR32(cpu.A[%d] + %s %s 0x%X, _v); cpu.cycles += 18; move_flags32(_v); }' % (s, b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            s,neg,n,b,x,L=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4)),int(m.group(5)),m.group(6) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); WR32(cpu.A[%d] + %s %s 0x%X, _v); cpu.cycles += 26; move_flags32(_v); }' % (s, b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*\$([0-9a-fA-F]+)\.l$', op)
        if m:
            b,x,L,addr=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4),16)
            addr=addr&0xFFFFFF
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _v = RD16(cpu.A[%d] + %s); WR16(0x%X, _v); cpu.cycles += 26; move_flags16(_v); }' % (b, ix, addr))
            continue
        m=re.match(r'move\.b\s+#\$([0-9a-fA-F]+),\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; b=int(m.group(2)); x=int(m.group(3)); L=m.group(4) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { WR8(cpu.A[%d] + %s, 0x%X); cpu.cycles += 18; move_flags8(0x%X); }' % (b, ix, imm, imm))
            continue
        m=re.match(r'adda\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*a([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; a=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  cpu.A[%d] += (uint32_t)(int32_t)(int16_t)RD16(cpu.A[%d] + %s %s 0x%X); cpu.cycles += 18;' % (a, b, ix, '-' if neg else '+', n))
            continue
        m=re.match(r'movep\.l\s+d([0-7]),\s*\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            d,n,b=int(m.group(1)),int(m.group(2),16),int(m.group(3))
            out.append('  { uint32_t _v = cpu.D[%d]; WR8(cpu.A[%d] + 0x%X, (_v >> 24) & 0xFF); WR8(cpu.A[%d] + 0x%X + 2, (_v >> 16) & 0xFF); WR8(cpu.A[%d] + 0x%X + 4, (_v >> 8) & 0xFF); WR8(cpu.A[%d] + 0x%X + 6, _v & 0xFF); cpu.cycles += 24; move_flags32(_v); }' % (d, b, n, b, n, b, n, b, n))
            continue
        m=re.match(r'move\.l\s+#\$([0-9a-fA-F]+),\s*\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            out.append('  { WR32(cpu.A[%d], 0x%X); cpu.cycles += 20; move_flags32(0x%X); }' % (a, imm, imm))
            continue
        m=re.match(r'ror\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint32_t _v = cpu.D[%d]; uint32_t _c = 0; for (int _i = 0; _i < %d; _i++) { _c = _v & 1; _v = (_v >> 1) | (_c << 31); } cpu.D[%d] = _v; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x001F; cpu.SR |= _x; if (_c) cpu.SR |= 0x0001; if ((int32_t)_v < 0) cpu.SR |= 0x0008; if (_v == 0) cpu.SR |= 0x0004; cpu.cycles += (8 + 2*%d); }' % (d, cnt, d, cnt))
            continue
        m=re.match(r'roxr\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=32
            out.append('  { uint32_t _v = cpu.D[%d]; uint32_t _x = (cpu.SR & 0x10) ? 1 : 0; uint32_t _c = 0; for (int _i = 0; _i < %d; _i++) { _c = _v & 1; _v = (_v >> 1) | (_x << 31); _x = _c; } cpu.D[%d] = _v; cpu.SR &= ~0x001F; if (_c) cpu.SR |= 0x0011; if ((int32_t)_v < 0) cpu.SR |= 0x0008; if (_v == 0) cpu.SR |= 0x0004; cpu.cycles += (8 + 2*%d); }' % (d, cnt, d, cnt))
            continue
        m=re.match(r'roxr\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=16
            out.append('  { uint16_t _v = cpu.D[%d] & 0xFFFF; uint16_t _x = (cpu.SR & 0x10) ? 1 : 0; uint16_t _c = 0; for (int _i = 0; _i < %d; _i++) { _c = _v & 1; _v = ((_v >> 1) | (_x << 15)) & 0xFFFF; _x = _c; } cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.SR &= ~0x001F; if (_c) cpu.SR |= 0x0011; if ((int16_t)_v < 0) cpu.SR |= 0x0008; if (_v == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, d, d, cnt))
            continue
        m=re.match(r'roxl\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=32
            out.append('  { uint32_t _v = cpu.D[%d]; uint32_t _x = (cpu.SR & 0x10) ? 1 : 0; uint32_t _c = 0; for (int _i = 0; _i < %d; _i++) { _c = (_v >> 31) & 1; _v = (_v << 1) | _x; _x = _c; } cpu.D[%d] = _v; cpu.SR &= ~0x001F; if (_c) cpu.SR |= 0x0011; if ((int32_t)_v < 0) cpu.SR |= 0x0008; if (_v == 0) cpu.SR |= 0x0004; cpu.cycles += (8 + 2*%d); }' % (d, cnt, d, cnt))
            continue
        m=re.match(r'asl\.b\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; uint32_t _lo = (_v >> (8-%d)) & 1; uint8_t _r = (_v << %d) & 0xFF; cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.SR &= ~0x001F; if (_lo) cpu.SR |= 0x0011; if ((int8_t)_r < 0) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, cnt, d, d, cnt))
            continue
        m=re.match(r'or\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint32_t _r = cpu.D[%d] | RD32(cpu.A[%d] %s 0x%X); cpu.D[%d] = _r; cpu.cycles += 18; or_flags32(_r); }' % (d, b, '-' if neg else '+', n, d))
            continue
        m=re.match(r'add\.w\s+d([0-7]),\s*(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            d,neg,n=int(m.group(1)),m.group(2) is not None,int(m.group(3),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _r; add_flags16(RD16(0x%X), cpu.D[%d] & 0xFFFF, &_r); WR16(0x%X, _r); cpu.cycles += 16; }' % (ea, d, ea))
            continue
        m=re.match(r'adda\.w\s+\(a([0-7])\)\+,\s*a([0-7])$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); cpu.A[%d] += 2; cpu.A[%d] += (uint32_t)(int32_t)(int16_t)_v; cpu.cycles += 12; }' % (s, s, a))
            continue
        m=re.match(r'cmp\.b\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { cpu.cycles += 12; cmp_flags8(cpu.D[%d] & 0xFF, RD8(0x%X)); }' % (d, ea))
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); b1=int(m.group(3)); x1=int(m.group(4)); L1=m.group(5) is not None; neg2=m.group(6) is not None; n2=int(m.group(7),16); b2=int(m.group(8))
            ix1='(int32_t)cpu.D[%d]' % x1 if L1 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x1
            out.append('  { uint32_t _v = RD32(cpu.A[%d] + %s %s 0x%X); WR32(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 30; move_flags32(_v); }' % (b1, ix1, '-' if neg1 else '+', n1, b2, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'lsr\.w\s+\(a([0-7])\)$', op)
        if m:
            a=int(m.group(1))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); uint32_t _c = _v & 1; uint16_t _r = (_v >> 1) & 0xFFFF; WR16(cpu.A[%d], _r); cpu.SR &= ~0x001F; if (_c) cpu.SR |= 0x0011; if (_r & 0x8000) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += 12; }' % (a, a))
            continue
        m=re.match(r'lsr\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _v = RD16(_ea); uint32_t _c = _v & 1; uint16_t _r = (_v >> 1) & 0xFFFF; WR16(_ea, _r); cpu.SR &= ~0x001F; if (_c) cpu.SR |= 0x0011; if (_r & 0x8000) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += 16; }' % (b, '-' if neg else '+', n))
            continue
        m=re.match(r'lsr\.w\s+(-)?\$([0-9a-fA-F]+)\.w$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16)
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint16_t _v = RD16(0x%X); uint32_t _c = _v & 1; uint16_t _r = (_v >> 1) & 0xFFFF; WR16(0x%X, _r); cpu.SR &= ~0x001F; if (_c) cpu.SR |= 0x0011; if (_r & 0x8000) cpu.SR |= 0x0008; if (_r == 0) cpu.SR |= 0x0004; cpu.cycles += 16; }' % (ea, ea))
            continue
        m=re.match(r'cmp\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16); d=int(m.group(2))
            out.append('  { cpu.cycles += 12; cmp_flags32(cpu.D[%d], 0x%X); }' % (d, imm))
            continue
        m=re.match(r'move\.w\s+\$([0-9a-fA-F]+)\.l,\s*\(a([0-7])\)$', op)
        if m:
            addr=int(m.group(1),16)&0xFFFFFF; a=int(m.group(2))
            out.append('  { uint16_t _v = RD16(0x%X); WR16(cpu.A[%d], _v); cpu.cycles += 20; move_flags16(_v); }' % (addr, a))
            continue
        m=re.match(r'move\.l\s+#\$([0-9a-fA-F]+),\s*\$([0-9a-fA-F]+)\.l$', op)
        if m:
            imm=int(m.group(1),16); addr=int(m.group(2),16)&0xFFFFFF
            out.append('  { WR32(0x%X, 0x%X); cpu.cycles += 28; move_flags32(0x%X); }' % (addr, imm, imm))
            continue
        m=re.match(r'move\.b\s+\(a([0-7]),d([0-7])(\.l)?\),\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            b1=int(m.group(1)); x1=int(m.group(2)); L1=m.group(3) is not None; b2=int(m.group(4)); x2=int(m.group(5)); L2=m.group(6) is not None
            ix1='(int32_t)cpu.D[%d]' % x1 if L1 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x1
            ix2='(int32_t)cpu.D[%d]' % x2 if L2 else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x2
            out.append('  { uint8_t _v = RD8(cpu.A[%d] + %s); WR8(cpu.A[%d] + %s, _v); cpu.cycles += 24; move_flags8(_v); }' % (b1, ix1, b2, ix2))
            continue
        m=re.match(r'cmpa\.l\s+\(a([0-7])\)\+,\s*a([0-7])$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { cpu.cycles += 14; cmpa_flags32(cpu.A[%d], (int32_t)RD32(cpu.A[%d])); cpu.A[%d] += 4; }' % (a, s, s))
            continue
        m=re.match(r'cmpi\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4)); x=int(m.group(5)); L=m.group(6) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { cpu.cycles += 18; cmp_flags16(RD16(cpu.A[%d] + %s %s 0x%X), 0x%X); }' % (b, ix, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'addi\.w\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _r; add_flags16(RD16(_ea), 0x%X, &_r); WR16(_ea, _r); cpu.cycles += 20; }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'movea\.w\s+\(a([0-7]),d([0-7])(\.l)?\),\s*a([0-7])$', op)
        if m:
            b,x,L,a=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  cpu.A[%d] = (uint32_t)(int32_t)(int16_t)RD16(cpu.A[%d] + %s); cpu.cycles += 12;' % (a, b, ix))
            continue
        m=re.match(r'pea\.l\s+\$([0-9a-fA-F]+)\.l$', op)
        if m:
            addr=int(m.group(1),16)&0xFFFFFFFF
            out.append('  cpu.A[7] -= 4; WR32(cpu.A[7], 0x%X); cpu.cycles += 12;' % addr)
            continue
        m=re.match(r'addi\.l\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16); neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint32_t _r; add_flags32(RD32(_ea), 0x%X, &_r); WR32(_ea, _r); cpu.cycles += 32; }' % (b, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'move\.l\s+\(a([0-7])\),\s*\(a([0-7])\)$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); WR32(cpu.A[%d], _v); cpu.cycles += 20; move_flags32(_v); }' % (s, a))
            continue
        m=re.match(r'muls\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { int32_t _r = (int32_t)(int16_t)(cpu.D[%d] & 0xFFFF) * (int32_t)(int16_t)RD16(cpu.A[%d] %s 0x%X); cpu.D[%d] = (uint32_t)_r; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r < 0) cpu.SR |= 0x0008; cpu.cycles += 38; }' % (d, b, '-' if neg else '+', n, d))
            continue
        m=re.match(r'move\.b\s+\(a([0-7]),d([0-7])(\.l)?\),\s*\(a([0-7])\)$', op)
        if m:
            b,x,L,a=int(m.group(1)),int(m.group(2)),m.group(3) is not None,int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint8_t _v = RD8(cpu.A[%d] + %s); WR8(cpu.A[%d], _v); cpu.cycles += 18; move_flags8(_v); }' % (b, ix, a))
            continue
        m=re.match(r'btst\s+d([0-7]),\s*\(a([0-7])\)$', op)
        if m:
            dd,b=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _b = RD8(cpu.A[%d]); uint8_t _n = cpu.D[%d] & 7; if (_b & (1u<<_n)) cpu.SR &= ~0x0004; else cpu.SR |= 0x0004; cpu.cycles += 8; }' % (b, dd))
            continue
        m=re.match(r'move\.b\s+\(a([0-7])\)\+,\s*\(a([0-7])\)$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint8_t _v = RD8(cpu.A[%d]); cpu.A[%d] += 1; WR8(cpu.A[%d], _v); cpu.cycles += 12; move_flags8(_v); }' % (s, s, a))
            continue
        m=re.match(r'move\.b\s+\(a([0-7])\)\+,\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            s,neg,n,b=int(m.group(1)),m.group(2) is not None,int(m.group(3),16),int(m.group(4))
            out.append('  { uint8_t _v = RD8(cpu.A[%d]); cpu.A[%d] += 1; WR8(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 16; move_flags8(_v); }' % (s, s, b, '-' if neg else '+', n))
            continue
        m=re.match(r'cmpi\.b\s+#\$([0-9a-fA-F]+),\s*\(a([0-7])\)\+$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; a=int(m.group(2))
            out.append('  { cpu.cycles += 12; cmp_flags8(RD8(cpu.A[%d]), 0x%X); cpu.A[%d] += 1; }' % (a, imm, a))
            continue
        m=re.match(r'tst\.l\s+\$([0-9a-fA-F]+)\.l$', op)
        if m:
            addr=int(m.group(1),16)&0xFFFFFF
            out.append('  { cpu.cycles += 20; tst_flags32(RD32(0x%X)); }' % addr)
            continue
        m=re.match(r'cmpa\.w\s+(-)?\$([0-9a-fA-F]+)\.w,\s*a([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); a=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { cpu.cycles += 14; cmpa_flags32(cpu.A[%d], (int32_t)(int16_t)RD16(0x%X)); }' % (a, ea))
            continue
        m=re.match(r'not\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3))
            out.append('  { uint32_t _ea = cpu.A[%d] %s 0x%X; uint16_t _r = (~RD16(_ea)) & 0xFFFF; WR16(_ea, _r); uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x000F; cpu.SR |= _x; if (_r == 0) cpu.SR |= 0x0004; if (_r & 0x8000) cpu.SR |= 0x0008; cpu.cycles += 16; }' % (b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.w\s+\(a([0-7])\)\+,\s*\(a([0-7])\)$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint16_t _v = RD16(cpu.A[%d]); cpu.A[%d] += 2; WR16(cpu.A[%d], _v); cpu.cycles += 12; move_flags16(_v); }' % (s, s, a))
            continue
        m=re.match(r'sub\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7]),d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None; d=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _r; sub_flags16(cpu.D[%d] & 0xFFFF, RD16(cpu.A[%d] + %s %s 0x%X), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 14; }' % (d, b, ix, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\.w,\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            neg1=m.group(1) is not None; n1=int(m.group(2),16); neg2=m.group(3) is not None; n2=int(m.group(4),16); b=int(m.group(5))
            ea1=(0xFF0000+(0x10000-n1)) if neg1 or n1>=0x8000 else n1
            out.append('  { uint8_t _v = RD8(0x%X); WR8(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 20; move_flags8(_v); }' % (ea1, b, '-' if neg2 else '+', n2))
            continue
        m=re.match(r'move\.l\s+\$([0-9a-fA-F]+)\(pc,d([0-7])(\.l)?\),\s*-\(a([0-7])\)$', op)
        if m:
            base=int(m.group(1),16)&0xFFFFFF; x=int(m.group(2)); L=m.group(3) is not None; a=int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = RD32(0x%X + %s); cpu.A[%d] -= 4; WR32(cpu.A[%d], _v); cpu.cycles += 26; move_flags32(_v); }' % (base, ix, a, a))
            continue
        m=re.match(r'move\.w\s+\$([0-9a-fA-F]+)\(pc,d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            base=int(m.group(1),16)&0xFFFFFF; x=int(m.group(2)); L=m.group(3) is not None; d=int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _v = RD16(0x%X + %s); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _v; cpu.cycles += 14; move_flags16(_v); }' % (base, ix, d, d))
            continue
        m=re.match(r'move\.w\s+\$([0-9a-fA-F]+)\(pc,d([0-7])(\.l)?\),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7])\)$', op)
        if m:
            base=int(m.group(1),16)&0xFFFFFF; x=int(m.group(2)); L=m.group(3) is not None; neg=m.group(4) is not None; n=int(m.group(5),16); b=int(m.group(6))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint16_t _v = RD16(0x%X + %s); WR16(cpu.A[%d] %s 0x%X, _v); cpu.cycles += 12; move_flags16(_v); }' % (base, ix, b, '-' if neg else '+', n))
            continue
        m=re.match(r'move\.b\s+\$([0-9a-fA-F]+)\(pc,d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            base=int(m.group(1),16)&0xFFFFFF; x=int(m.group(2)); L=m.group(3) is not None; d=int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint8_t _v = RD8(0x%X + %s); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; cpu.cycles += 14; move_flags8(_v); }' % (base, ix, d, d))
            continue
        m=re.match(r'movea\.l\s+\$([0-9a-fA-F]+)\(pc,d([0-7])(\.l)?\),\s*a([0-7])$', op)
        if m:
            base=int(m.group(1),16)&0xFFFFFF; x=int(m.group(2)); L=m.group(3) is not None; a=int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  cpu.A[%d] = RD32(0x%X + %s); cpu.cycles += 18;' % (a, base, ix))
            continue
        m=re.match(r'lea\.l\s+\$([0-9a-fA-F]+)\(pc,d([0-7])(\.l)?\),\s*a([0-7])$', op)
        if m:
            base=int(m.group(1),16)&0xFFFFFF; x=int(m.group(2)); L=m.group(3) is not None; a=int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  cpu.A[%d] = 0x%X + %s; cpu.cycles += 12;' % (a, base, ix))
            continue
        m=re.match(r'add\.b\s+\$([0-9a-fA-F]+)\(pc,d([0-7])(\.l)?\),\s*d([0-7])$', op)
        if m:
            base=int(m.group(1),16)&0xFFFFFF; x=int(m.group(2)); L=m.group(3) is not None; d=int(m.group(4))
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint8_t _r; add_flags8(cpu.D[%d] & 0xFF, RD8(0x%X + %s), &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 14; }' % (d, base, ix, d, d))
            continue
        m=re.match(r'jmp\s+\$([0-9a-fA-F]+)\(pc\)$', op)
        if m:
            ta=int(m.group(1),16)
            assert ta in names, 'jmp(pc) to unknown $%x' % ta
            if entry_of.get(names[ta])==e:  # v21_topalias_20261206 (self-head = loop)
                if cname(names[ta]) not in entry_cnames:
                    out.append('  goto %s;' % cname(names[ta]))
                else:
                    out.append('  cpu.cycles += 10; goto %s_top;' % cname(e))  # v35_cost_20261206
            else:
                out.append('  %s(); return;' % cname(names[ta]))
            continue
        m=re.match(r'jsr\s+\(a([0-7])\)$', op)
        if m:
            a=int(m.group(1))
            out.append('  cpu.cycles += 16; dispatch(cpu.A[%d]);' % a)  # v35_cost_20261206 fork jsr (An)
            continue
        m=re.match(r'jmp\s+\(a([0-7])\)$', op)
        if m:
            a=int(m.group(1))
            out.append('  cpu.cycles += 8; dispatch(cpu.A[%d]); return;' % a)  # v35_cost_20261206 fork jmp (An)
            continue
        m=re.match(r'jsr\s+\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            b=int(m.group(1)); x=int(m.group(2)); L=m.group(3) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            if re.match(r'lea\.l\s+\$1b24\.l,\s*a%d$' % b, _pp or ""):
                out.append('  { uint32_t _t = cpu.A[%d] + %s; cpu.cycles += 22; dispatch(_t); }' % (b, ix))  # v16_btnidx_20261212: single ROM site 0x1AB8 (lea $1b24+a1 then jsr (a1,d0)) is base+offset into code
            else:
                out.append('  { uint32_t _t = RD32(cpu.A[%d] + %s); cpu.cycles += 22; dispatch(_t); }' % (b, ix))  # general case: pointer-table deref (v9u fixture; any non-1AB8 site)
            continue
        m=re.match(r'divu\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { divu_w(&cpu.D[%d], 0x%X); cpu.cycles += 140; }' % (d, imm))
            continue
        m=re.match(r'divu\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { divu_w(&cpu.D[%d], cpu.D[%d] & 0xFFFF); cpu.cycles += 140; }' % (d, s))
            continue
        m=re.match(r'divs\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { divs_w(&cpu.D[%d], (int16_t)(cpu.D[%d] & 0xFFFF)); cpu.cycles += 140; }' % (d, s))
            continue
        m=re.match(r'lsl\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            c,d=int(m.group(1)),int(m.group(2))
            out.append('  { lsl_dyn(&cpu.D[%d], cpu.D[%d], 2); cpu.cycles += 2*(cpu.D[%d]&63)+8; }' % (d, c, c))
            continue
        m=re.match(r'lsl\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            c,d=int(m.group(1)),int(m.group(2))
            out.append('  { lsl_dyn(&cpu.D[%d], cpu.D[%d], 1); cpu.cycles += 2*(cpu.D[%d]&63)+6; }' % (d, c, c))
            continue
        m=re.match(r'lsr\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            c,d=int(m.group(1)),int(m.group(2))
            out.append('  { lsr_dyn(&cpu.D[%d], cpu.D[%d], 2); cpu.cycles += 2*(cpu.D[%d]&63)+8; }' % (d, c, c))
            continue
        m=re.match(r'lsr\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            c,d=int(m.group(1)),int(m.group(2))
            out.append('  { lsr_dyn(&cpu.D[%d], cpu.D[%d], 1); cpu.cycles += 2*(cpu.D[%d]&63)+6; }' % (d, c, c))
            continue
        m=re.match(r'asl\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            c,d=int(m.group(1)),int(m.group(2))
            out.append('  { asl_dyn(&cpu.D[%d], cpu.D[%d], 2); cpu.cycles += 2*(cpu.D[%d]&63)+8; }' % (d, c, c))
            continue
        m=re.match(r'asl\.w\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            c,d=int(m.group(1)),int(m.group(2))
            out.append('  { asl_dyn(&cpu.D[%d], cpu.D[%d], 1); cpu.cycles += 2*(cpu.D[%d]&63)+6; }' % (d, c, c))
            continue
        m=re.match(r'asr\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            c,d=int(m.group(1)),int(m.group(2))
            out.append('  { asr_dyn(&cpu.D[%d], cpu.D[%d], 2); cpu.cycles += 2*(cpu.D[%d]&63)+8; }' % (d, c, c))
            continue
        m=re.match(r'ror\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            c,d=int(m.group(1)),int(m.group(2))
            out.append('  { ror_dyn(&cpu.D[%d], cpu.D[%d], 2); cpu.cycles += 2*(cpu.D[%d]&63)+8; }' % (d, c, c))
            continue
        m=re.match(r'addx\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { addx_dyn(&cpu.D[%d], cpu.D[%d], 2); cpu.cycles += 8; }' % (d, s))
            continue
        m=re.match(r'subx\.l\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { subx_dyn(&cpu.D[%d], cpu.D[%d], 2); cpu.cycles += 8; }' % (d, s))
            continue
        m=re.match(r'subx\.b\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { subx_dyn(&cpu.D[%d], cpu.D[%d], 0); cpu.cycles += 4; }' % (d, s))
            continue
        m=re.match(r'sbcd\.b\s+d([0-7]),\s*d([0-7])$', op)
        if m:
            s,d=int(m.group(1)),int(m.group(2))
            out.append('  { sbcd_8(&cpu.D[%d], cpu.D[%d]); cpu.cycles += 6; }' % (d, s))
            continue
        m=re.match(r'jmp\s+\$([0-9a-fA-F]+)\(pc,d([0-7])\)$', op)
        if m:
            base=int(m.group(1),16)&0xFFFFFF; x=int(m.group(2))
            rows=dismap.get(base)
            if rows:
                def _swcase(o_t, _e=e):  # v21_topalias_20261206 (F_ heads called; own head loops)
                    o,t=o_t
                    if cname(t) in entry_cnames:
                        if cname(t)==cname(_e):
                            return 'case 0x%X: goto %s_top;' % (o, cname(_e))
                        return 'case 0x%X: %s(); return;' % (o, cname(t))
                    return 'case 0x%X: goto %s;' % (o, cname(t))
                sw=' '.join(_swcase(ot) for ot in sorted(rows))
                out.append('  { uint32_t _j = (int32_t)(int16_t)(cpu.D[%d] & 0xFFFF); switch (_j) { %s default: ml_trap(_j, __func__); return; } }' % (x, sw))
            else:
                out.append('  { uint32_t _t = 0x%X + (int32_t)(int16_t)(cpu.D[%d] & 0xFFFF); dispatch(_t); return; }' % (base, x))
            continue
        m=re.match(r'and\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) & RD16(cpu.A[%d] %s 0x%X); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 12; and_flags16(_r); }' % (d, b, '-' if neg else '+', n, d, d))
            continue
        m=re.match(r'rol\.l\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint32_t _v = cpu.D[%d]; uint32_t _c = 0; for (int _i = 0; _i < %d; _i++) { _c = (_v >> 31) & 1; _v = (_v << 1) | _c; } cpu.D[%d] = _v; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x001F; cpu.SR |= _x; if (_c) cpu.SR |= 0x0001; if ((int32_t)_v < 0) cpu.SR |= 0x0008; if (_v == 0) cpu.SR |= 0x0004; cpu.cycles += (8 + 2*%d); }' % (d, cnt, d, cnt))
            continue
        m=re.match(r'ori\.b\s+#\$([0-9a-fA-F]+),\s*(-)?\$([0-9a-fA-F]+)\(a([0-7]),([da])([0-7])(\.l)?\)$', op)
        if m:
            imm=int(m.group(1),16)&0xFF; neg=m.group(2) is not None; n=int(m.group(3),16); b=int(m.group(4)); t=m.group(5); x=int(m.group(6)); L=m.group(7) is not None
            ix='(int32_t)cpu.%s[%d]' % ('A' if t=='a' else 'D', x) if L else '(int32_t)(int16_t)(cpu.%s[%d] & 0xFFFF)' % ('A' if t=='a' else 'D', x)
            out.append('  { uint32_t _ea = cpu.A[%d] + %s %s 0x%X; uint8_t _r = RD8(_ea) | 0x%X; WR8(_ea, _r); cpu.cycles += 20; logic_flags8(_r); }' % (b, ix, '-' if neg else '+', n, imm))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\.w,\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); x=int(m.group(4)); L=m.group(5) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            raw=(0x10000-n) if neg else n
            ea=raw if raw<0x8000 else 0xFF0000+raw
            out.append('  { uint8_t _v = RD8(0x%X); WR8(cpu.A[%d] + %s, _v); cpu.cycles += 22; move_flags8(_v); }' % (ea, b, ix))
            continue
        m=re.match(r'addi\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint16_t _r; add_flags16(cpu.D[%d] & 0xFFFF, 0x%X, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; }' % (d, imm, d, d))
            continue
        m=re.match(r'subi\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint16_t _r; sub_flags16(cpu.D[%d] & 0xFFFF, 0x%X, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; }' % (d, imm, d, d))
            continue
        m=re.match(r'ori\.w\s+#\$([0-9a-fA-F]+),\s*d([0-7])$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; d=int(m.group(2))
            out.append('  { uint16_t _r = (cpu.D[%d] & 0xFFFF) | 0x%X; cpu.D[%d] = (cpu.D[%d] & 0xFFFF0000) | _r; cpu.cycles += 8; or_flags16(_r); }' % (d, imm, d, d))
            continue
        m=re.match(r'subq\.w\s+#\$([0-9a-fA-F]+),\s*\$([0-9a-fA-F]+)\.l$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; n=int(m.group(2),16)&0xFFFFFF
            out.append('  { uint16_t _r; sub_flags16(RD16(0x%X), 0x%X, &_r); WR16(0x%X, _r); cpu.cycles += 20; }' % (n, imm, n))
            continue
        m=re.match(r'addq\.w\s+#\$([0-9a-fA-F]+),\s*\$([0-9a-fA-F]+)\.l$', op)
        if m:
            imm=int(m.group(1),16)&0xFFFF; n=int(m.group(2),16)&0xFFFFFF
            out.append('  { uint16_t _r; add_flags16(RD16(0x%X), 0x%X, &_r); WR16(0x%X, _r); cpu.cycles += 20; }' % (n, imm, n))
            continue
        m=re.match(r'clr\.w\s+\$([0-9a-fA-F]+)\.l$', op)
        if m:
            n=int(m.group(1),16)&0xFFFFFF
            out.append('  WR16(0x%X, 0); cpu.SR &= ~0x000F; cpu.SR |= 0x0004; cpu.cycles += 16;' % n)
            continue
        m=re.match(r'st\.b\s+\$([0-9a-fA-F]+)\.l$', op)
        if m:
            n=int(m.group(1),16)&0xFFFFFF
            out.append('  WR8(0x%X, 0xFF); cpu.cycles += 16;' % n)
            continue
        m=re.match(r'tst\.b\s+-\(a([0-7])\)$', op)
        if m:
            a=int(m.group(1))
            out.append('  { cpu.A[%d] -= 1; cpu.cycles += 10; tst_flags8(RD8(cpu.A[%d])); }' % (a, a))
            continue
        m=re.match(r'cmpi\.l\s+#\$([0-9a-fA-F]+),\s*\(a([0-7])\)$', op)
        if m:
            imm=int(m.group(1),16); a=int(m.group(2))
            out.append('  { cpu.cycles += 20; cmp_flags32(RD32(cpu.A[%d]), 0x%X); }' % (a, imm))
            continue
        m=re.match(r'cmp\.l\s+\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { cpu.cycles += 14; cmp_flags32(cpu.D[%d], RD32(cpu.A[%d])); }' % (d, a))
            continue
        m=re.match(r'movep\.l\s+\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            n,b,d=int(m.group(1),16),int(m.group(2)),int(m.group(3))
            out.append('  { uint32_t _v = ((uint32_t)RD8(cpu.A[%d] + 0x%X) << 24) | ((uint32_t)RD8(cpu.A[%d] + 0x%X + 2) << 16) | ((uint32_t)RD8(cpu.A[%d] + 0x%X + 4) << 8) | RD8(cpu.A[%d] + 0x%X + 6); cpu.D[%d] = _v; cpu.cycles += 8; move_flags32(_v); }' % (b, n, b, n, b, n, b, n, d))
            continue
        m=re.match(r'move\.l\s+d([0-7]),\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            s,b,x,L=int(m.group(1)),int(m.group(2)),int(m.group(3)),m.group(4) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = cpu.D[%d]; WR32(cpu.A[%d] + %s, _v); cpu.cycles += 18; move_flags32(_v); }' % (s, b, ix))
            continue
        m=re.match(r'move\.l\s+a([0-7]),\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            s,b,x,L=int(m.group(1)),int(m.group(2)),int(m.group(3)),m.group(4) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = cpu.A[%d]; WR32(cpu.A[%d] + %s, _v); cpu.cycles += 18; move_flags32(_v); }' % (s, b, ix))
            continue
        m=re.match(r'move\.l\s+\$([0-9a-fA-F]+)\.l,\s*d([0-7])$', op)
        if m:
            n=int(m.group(1),16)&0xFFFFFF; d=int(m.group(2))
            out.append('  { uint32_t _v = RD32(0x%X); cpu.D[%d] = _v; cpu.cycles += 20; move_flags32(_v); }' % (n, d))
            continue
        m=re.match(r'move\.l\s+\$([0-9a-fA-F]+)\.l,\s*\(a([0-7]),d([0-7])(\.l)?\)$', op)
        if m:
            n=int(m.group(1),16)&0xFFFFFF; b=int(m.group(2)); x=int(m.group(3)); L=m.group(4) is not None
            ix='(int32_t)cpu.D[%d]' % x if L else '(int32_t)(int16_t)(cpu.D[%d] & 0xFFFF)' % x
            out.append('  { uint32_t _v = RD32(0x%X); WR32(cpu.A[%d] + %s, _v); cpu.cycles += 34; move_flags32(_v); }' % (n, b, ix))  # v35g_mvli_20261206 (oracle 238MCLK=34)
            continue
        m=re.match(r'move\.l\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*\(a([0-7])\)\+$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); a=int(m.group(4))
            out.append('  { uint32_t _v = RD32(cpu.A[%d] %s 0x%X); WR32(cpu.A[%d], _v); cpu.A[%d] += 4; cpu.cycles += 24; move_flags32(_v); }' % (b, '-' if neg else '+', n, a, a))
            continue
        m=re.match(r'move\.b\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*\(a([0-7])\)\+$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); a=int(m.group(4))
            out.append('  { uint8_t _v = RD8(cpu.A[%d] %s 0x%X); WR8(cpu.A[%d], _v); cpu.A[%d] += 1; cpu.cycles += 16; move_flags8(_v); }' % (b, '-' if neg else '+', n, a, a))
            continue
        m=re.match(r'move\.b\s+-\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            a=int(m.group(1)); d=int(m.group(2))
            out.append('  { cpu.A[%d] -= 1; uint8_t _v = RD8(cpu.A[%d]); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; cpu.cycles += 8; move_flags8(_v); }' % (a, a, d, d))
            continue
        m=re.match(r'adda\.l\s+a([0-7]),\s*a([0-7])$', op)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  cpu.A[%d] += cpu.A[%d]; cpu.cycles += 8;' % (a, s))
            continue
        m=re.match(r'suba\.l\s+a([0-7]),\s*a([0-7])$', op)  # v11_suba_20261206 (font_glyph island 0x14bca)
        if m:
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  cpu.A[%d] -= cpu.A[%d]; cpu.cycles += 8;' % (a, s))
            continue
        m=re.match(r'suba\.l\s+d([0-7]),\s*a([0-7])$', op)  # v11_suba_20261206 (same shape, Dn source)
        if m:
            d,a=int(m.group(1)),int(m.group(2))
            out.append('  cpu.A[%d] -= cpu.D[%d]; cpu.cycles += 8;' % (a, d))
            continue
        m=re.match(r'divu\.w\s+(-)?\$([0-9a-fA-F]+)\(a([0-7])\),\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); b=int(m.group(3)); d=int(m.group(4))
            out.append('  { divu_w(&cpu.D[%d], RD16(cpu.A[%d] %s 0x%X)); cpu.cycles += 140; }' % (d, b, '-' if neg else '+', n))
            continue
        m=re.match(r'add\.l\s+(-)?\$([0-9a-fA-F]+)\.w,\s*d([0-7])$', op)
        if m:
            neg=m.group(1) is not None; n=int(m.group(2),16); d=int(m.group(3))
            ea=(0xFF0000+(0x10000-n)) if neg or n>=0x8000 else n
            out.append('  { uint32_t _r; add_flags32(cpu.D[%d], RD32(0x%X), &_r); cpu.D[%d] = _r; cpu.cycles += 18; }' % (d, ea, d))
            continue
        m=re.match(r'ror[.]b #[$]([0-9a-fA-F]+), *d([0-7])$', op)
        if m:  # v26_rorb_20261206 (reset init; X kept, V=0, C=last out)
            cnt=int(m.group(1),16); d=int(m.group(2))
            if cnt==0: cnt=8
            out.append('  { uint8_t _v = cpu.D[%d] & 0xFF; uint8_t _c = 0; for (int _i = 0; _i < %d; _i++) { _c = _v & 1; _v = (_v >> 1) | (_c << 7); } cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _v; uint16_t _x = cpu.SR & 0x0010; cpu.SR &= ~0x001F; cpu.SR |= _x; if (_c) cpu.SR |= 0x0001; if (_v & 0x80) cpu.SR |= 0x0008; if (_v == 0) cpu.SR |= 0x0004; cpu.cycles += (6 + 2*%d); }' % (d, cnt, d, d, cnt))
            continue
        m=re.match(r'adda[.]l [(]a([0-7])[)][+], *a([0-7])$', op)
        if m:  # v26_addalpi_20261206 (reset init; ADDA: no flags)
            s,a=int(m.group(1)),int(m.group(2))
            out.append('  { uint32_t _v = RD32(cpu.A[%d]); cpu.A[%d] += 4; cpu.A[%d] += _v; cpu.cycles += 14; }' % (s, s, a))
            continue
        m=re.match(r'andi[.]l #[$]([0-9a-fA-F]+), *d([0-7])$', op)
        if m:  # v26_andil_20261206 (reset init; logic: X kept, V=C=0)
            imm=int(m.group(1),16); d=int(m.group(2))
            out.append('  { uint32_t _r = cpu.D[%d] & 0x%X; cpu.D[%d] = _r; and_flags32(_r); cpu.cycles += 16; }' % (d, imm, d))
            continue
        m=re.match(r'addi[.]l #[$]([0-9a-fA-F]+), *d([0-7])$', op)
        if m:  # v26_addil_20261206 (reset init)
            imm=int(m.group(1),16); d=int(m.group(2))
            out.append('  { uint32_t _r; add_flags32(cpu.D[%d], 0x%X, &_r); cpu.D[%d] = _r; cpu.cycles += 16; }' % (d, imm, d))
            continue
        m=re.match(r'subi[.]b #[$]([0-9a-fA-F]+), *d([0-7])$', op)
        if m:  # v26_subib_20261206 (reset init)
            imm=int(m.group(1),16)&0xFF; d=int(m.group(2))
            out.append('  { uint8_t _r; sub_flags8(cpu.D[%d] & 0xFF, 0x%X, &_r); cpu.D[%d] = (cpu.D[%d] & 0xFFFFFF00) | _r; cpu.cycles += 8; }' % (d, imm, d, d))
            continue
        m=re.match(r'move[.]w #[$]([0-9a-fA-F]+), *sr$', op)
        if m:  # v26_movetosr_20261206 (reset enters supervisor/IPL7)
            imm=int(m.group(1),16)&0xFFFF
            out.append('  cpu.SR = 0x%X; cpu.cycles += 12;  /* v26_movetosr */' % imm)
            continue
        m=re.match(r'move([.]wl)? a([0-7]), *usp$', op)
        if m:  # v26_usp_20261206 (reset parks USP; no reader anywhere)
            a=int(m.group(2))
            out.append('  cpu_usp = cpu.A[%d]; cpu.cycles += 4;  /* v26_usp */' % a)
            continue
        m=re.match(r'move([.]wl)? usp, *a([0-7])$', op)
        if m:  # v26_usp_20261206 (no sites; tracked value for honesty)
            a=int(m.group(2))
            out.append('  cpu.A[%d] = cpu_usp; cpu.cycles += 4;  /* v26_usp */' % a)
            continue
        m=re.match(r'illegal$', op)
        if m:
            out.append('  { ml_trap(0, __func__); return; }')
            continue
        raise AssertionError('unhandled op: '+op)
    # v24_fallthrough_20261206: fall off the end executes the next ROM entry.
    if _ei < len(entries) - 1:
        out.append('  ' + cname(entries[_ei + 1]) + '();')
    out.append('}')
_used_top=set()  # v22_deadtop_20261206: drop _top aliases no goto references
# v22b_deadtop_fix_20261206: plain-token scan (no regex escaping pitfalls)
for _ln in out:
    _g=_ln.find('goto ')
    if _g>=0:
        _tok=_ln[_g+5:].split()
        if _tok:
            _tok=_tok[0].rstrip(';')
            if _tok.endswith('_top'):
                _used_top.add(_tok)
def _keep_top(_ln):
    _s=_ln.strip()
    if _s.endswith('_top:;') and ' ' not in _s:
        return _s[:-2] in _used_top
    return True
out=[_ln for _ln in out if _keep_top(_ln)]
_tick_out=[]  # v35k_looptick_20261206: phase fidelity in memop-less loops (checksum/delay dbra).
for _ln in out:  # fork syncs on TIME (VINT/timeslice) mid-loop; memop-only pump_advance would go stale.
    if 'goto ' in _ln and 'pump_loop_tick' not in _ln:
        _tick_out.append('  pump_loop_tick();')
    _tick_out.append(_ln)
out=_tick_out
# v10_683c_rts_jump_20261209: F_683c rink_object_hook uses move.l a0,$6(sp)+pops+rts as computed jump via RTS (hook table $67b2). Lift emits JSR/RTS as C calls/returns with no emu-SP return address, so the $6 write corrupts caller stack (D3) and plain return misses the hook (second loop 7 vs 8, base off 0x2A, wild anim ptr -> F_15990 trap). Replace tail with SP fix + dispatch (only instance in mega.c).
_txt683c = '\n'.join(out)
_old683c = "  { uint32_t _v = cpu.A[0]; WR32(cpu.A[7] + 0x6, _v); cpu.cycles += 16; move_flags32(_v); }\n  { uint16_t _v = RD16(cpu.A[7]); cpu.A[7] += 2; cpu.D[0] = (cpu.D[0] & 0xFFFF0000) | _v; cpu.cycles += 8; move_flags16(_v); }\n  { cpu.A[0] = RD32(cpu.A[7]); cpu.A[7] += 4; cpu.cycles += 12; }"
_new683c = "  { uint32_t _hook = cpu.A[0]; { uint16_t _v = RD16(cpu.A[7]); cpu.A[7] += 2; cpu.D[0] = (cpu.D[0] & 0xFFFF0000) | _v; cpu.cycles += 8; move_flags16(_v); } { cpu.A[0] = RD32(cpu.A[7]); cpu.A[7] += 4; cpu.cycles += 12; } cpu.A[7] += 4; cpu.cycles += 8; dispatch(_hook); return; }"
if _old683c in _txt683c:
    _txt683c = _txt683c.replace(_old683c, _new683c, 1)
    assert _new683c in _txt683c, '683c replace failed'
elif FULL:
    raise AssertionError('683c tail missing')
out = _txt683c.split('\n')
# v11_pea_20261210: pea+rts computed jumps (19 sites).
_PEA = [0x1D90,0x929E,0xA6DE,0xAC30,0xC93C,0xCA22,0xD996,0xE32E,0xE51E,0xF640,0xFC84,0xFCD2,0xFD5E,0xFDE2,0xFE9C,0xFFFA,0x100E0,0x1021E,0x1122A,0xC958]
for _b in _PEA:
    _tag = "0x%X" % _b
    _jt = "_jt_%X" % _b
    for _i in range(len(out)):
        _ln = out[_i]
        if ("RD32(" + _tag) in _ln and "cpu.A[7] -= 4; WR32(cpu.A[7], _v)" in _ln:
            _lsr = out[_i+1]
            _ret = out[_i+2]
            assert ">> 2" in _lsr and "cpu.D[" in _lsr, "pea lsr mismatch"
            assert "cpu.cycles += 16; return;" in _ret, "pea ret mismatch"
            _s = _ln.find("RD32(")
            _d = _s + 5
            _n = 1
            while _n > 0:
                _c = _ln[_d]
                if _c == "(":
                    _n = _n + 1
                if _c == ")":
                    _n = _n - 1
                _d = _d + 1
            _rd = _ln[_s:_d]
            _nl1 = "  { uint32_t " + _jt + " = " + _rd + "; cpu.cycles += 26; move_flags32(" + _jt + ");"
            _nl3 = "    cpu.cycles += 16; dispatch(" + _jt + "); return; }"
            out[_i:_i+3] = [_nl1, _lsr, _nl3]
            break
    else:
        if FULL:
            raise AssertionError("pea site missing " + _tag)
        print("pea site absent (fixture, skipped) " + _tag)
print("pea+rts dispatch fixed")
# v11_pea thunk SP fix: retaddr-dispose lea dropped (lift keeps no emu-SP retaddr).
_THUNK = ["F_fce2_pea_fce2", "F_fcec_pea_fcec", "F_fdc8_island_fdc8"]
_cur = ""
_done = set()
for _i in range(len(out)):
    _ln = out[_i]
    if _ln.startswith("static void"):
        _cur = _ln
    if _cur not in _done and any(_h in _cur for _h in _THUNK) and "cpu.A[7] = cpu.A[7] + 0x4; cpu.cycles += 8;" in _ln:
        out[_i] = "    cpu.cycles += 8;"
        _done.add(_cur)
print("thunk SP fix done")

# v12_430e_20261210: retaddr-discard return (ROM 0x436A: lea 4,A7; rts,
# with no in-function push on that path). HW discards the jsr retaddr and
# resumes at the GRANDcaller, skipping the caller tail. Lift has no
# emu-SP retaddr, so the lea eats caller data (+4 drift; B6BC goalie at
# faceoff: 3836#1 returns +4, F962 D0 slot becomes 0xB8AC, motion spin
# stalls the game from frame ~1518). Skip-flag models HW control flow.
out.insert(1, "static int _skip430e_tail = 0;")
_cur = ""
_n430e = 0
for _i in range(len(out)):
    _ln = out[_i]
    if _ln.startswith("static void"):
        _cur = _ln
    if "F_430e_human_find_target" in _cur and "L_436a:;" in _ln:
        assert "cpu.A[7] = cpu.A[7] + 0x4; cpu.cycles += 8;" in out[_i+1], "430e moved"
        out[_i+1] = "  cpu.cycles += 8; _skip430e_tail = 1;"
        _n430e += 1
assert _n430e == 1 or not FULL, "430e count %d" % _n430e
print("430e retaddr-discard flagged")
_cur = ""
_nskip = 0
for _i in range(len(out)):
    _ln = out[_i]
    if _ln.startswith("static void"):
        _cur = _ln
    if ("F_4298_human_punch_search" in _cur or "F_42e0_human_check" in _cur) and _ln.strip() == "cpu.cycles += 18; F_430e_human_find_target();":
        out[_i] = _ln + chr(10) + "  if (_skip430e_tail) { _skip430e_tail = 0; return; }"
        _nskip += 1
assert _nskip == 3 or not FULL, "sites %d" % _nskip
print("430e skip checks:", _nskip)
for _i in range(len(out)):
    if out[_i].strip() == "case 0x430E: F_430e_human_find_target(); break;":
        out[_i] = "  case 0x430E: F_430e_human_find_target(); if (_skip430e_tail) { _skip430e_tail = 0; } break;"
        print("430e dispatch guarded")
        break
else:
    if FULL:
        raise AssertionError("dispatch 430E missing")
    print("430e dispatch absent (fixture, skipped)")


# v13_phunwind_20261210: rink-exit chain unwinds PAST its C caller (430e-class).
# fb38/fbe4 are never normal subroutines: every live call site first does
# lea 4,A7 (or pushes 6: f8e4 forfeit) and fb38 pops D0 (2) + fbe4 pops A5 (4).
# The ffd6-L_ffe0 (phase-8 stoppage exit) and fc58-tick paths discard the
# callers frame (R_fc + word + R_f962 = 10): HW never returns through f9da,
# but lift C-calls do, resuming f9da->faa0 with A7 +10 (observed post-fc58
# A7=4 at f=2357, game stalls). Snapshot at the lea, restore at fbe4s pop,
# skip f9das faa0 continuation once. Other lea+fb38 sites (26639/26653/...
# never fired in 2360f) keep old behavior until proven.
out.insert(1, "static uint32_t _snapA7 = 0, _snapM = 0;");
out.insert(1, "static int _skipPhaseUnwind = 0;");
_cur = "";
_nlea = 0;
for _i in range(len(out)):
    _ln = out[_i];
    if _ln.startswith("static void"):
        _cur = _ln;
    if "cpu.A[7] = cpu.A[7] + 0x4; cpu.cycles += 8;" in _ln and _cur.split("F_")[1].split("(")[0] in ("fc58_rink_phase_step", "fe1c_phase_goal_exit", "fe66_phase_phase_fight", "ff84_phase_next_period", "ffd6_phase_phase_stoppage", "1008e_phase_phase_game_over", "10182_phase_phase_waste_ref", "101ce_phase_phase_forfeit", "1024a_phase_banner_show"):
        out[_i] = "  _snapA7 = cpu.A[7]; _snapM = RD32(cpu.A[7] + 4); _skipPhaseUnwind = 1;" + chr(10) + _ln;
        _nlea += 1;
assert _nlea == 9 or not FULL, "lea sites %d" % _nlea;
print("phase unwind snapshots:", _nlea);
_cur = "";
_nbe = 0;
for _i in range(len(out)):
    _ln = out[_i];
    if _ln.startswith("static void"):
        _cur = _ln;
    if "F_fbe4_rink_attract_end" in _cur and _ln.strip() == "{ cpu.A[5] = RD32(cpu.A[7]); cpu.A[7] += 4; cpu.cycles += 12; }":
        out[_i] = _ln + chr(10) + "  if (_skipPhaseUnwind) { WR32(_snapA7 + 4, _snapM); cpu.A[7] = _snapA7; }";
        _nbe += 1;
assert _nbe == 1 or not FULL, "fbe4 pop %d" % _nbe;
print("phase unwind restore done");
_cur = "";
_nfa = 0;
for _i in range(len(out)):
    _ln = out[_i];
    if _ln.startswith("static void"):
        _cur = _ln;
    if "F_f9da_rink_camera_target" in _cur and "F_faa0_rink_draws();" in _ln:
        _ind = _ln[:len(_ln) - len(_ln.lstrip())];
        out[_i] = _ind + "if (_skipPhaseUnwind) { _skipPhaseUnwind = 0; } else { " + _ln.strip() + " }";
        _nfa += 1;
assert _nfa == 1 or not FULL, "faa0 sites %d" % _nfa;
print("phase unwind skip done");
# v15_menuloop_20261210: scoreboard menu poll nests host stack (8d6e<->8e94).
# ROM runs it flat (jmp both ways); lift C-calls nest +2/poll round and blow
# the host stack (~35k frames by f43710, SIGSEGV). 8d6e entry == its top label
# (no entry pushes), so re-poll == goto top. 8e94 tail -> bare return; 8d6e
# call site loops to top unless 8e94 took its L_8eca exit path (flagged).
out.insert(1, "static int _menuExit8e94 = 0;");
_cur = "";
_n15a = 0;
for _i in range(len(out)):
    _ln = out[_i];
    if _ln.startswith("static void"):
        _cur = _ln;
    if "F_8e94_scoreboard_menu_input" in _cur and _ln.strip() == "cpu.cycles += 10; F_8d6e_island_8d6e(); return;":
        out[_i] = "  cpu.cycles += 10; return;";
        _n15a += 1;
assert _n15a == 1 or not FULL, "8e94 tail %d" % _n15a;
print("menu tail cut");
_cur = "";
_n15b = 0;
for _i in range(len(out)):
    _ln = out[_i];
    if _ln.startswith("static void"):
        _cur = _ln;
    if "F_8d6e_island_8d6e" in _cur and "F_8e94_scoreboard_menu_input(); return;" in _ln and _ln.strip().startswith("if "):
        out[_i] = _ln.replace("F_8e94_scoreboard_menu_input(); return;", "F_8e94_scoreboard_menu_input(); if (_menuExit8e94) { _menuExit8e94 = 0; return; } goto F_8d6e_island_8d6e_top;");
        _n15b += 1;
assert _n15b == 1 or not FULL, "8d6e site %d" % _n15b;
print("menu loop closed");
_cur = "";
_n15c = 0;
for _i in range(len(out)):
    _ln = out[_i];
    if _ln.startswith("static void"):
        _cur = _ln;
    if "F_8e94_scoreboard_menu_input" in _cur and "F_149cc_fade_out_start();" in _ln:
        out[_i] = "  _menuExit8e94 = 1;" + chr(10) + _ln;
        _n15c += 1;
assert _n15c == 1 or not FULL, "exit flag %d" % _n15c;
print("menu exit flagged");
open(dst,'w').write('\n'.join(out)+'\n')
print('lifted', len(entries), 'entries ->', dst)

# v9q_tails_20261206

# v9q_stsf_dn_20261206

# v9r_tails_20261206

# v9r_predec_fix_20261206

# v9s_tails_20261206

# v9s_pea32_20261206

# v9t_pcrel_20261206

# v9u_dispatch_20261206

# v9v_div_20261206

# v9w_shiftx_20261206

# v9x_dispatch_20261206

# v9y_tails_20261206
