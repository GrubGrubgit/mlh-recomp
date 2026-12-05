# survey.py: liftability per labeled function, in-process (fast)
import sys, re
sys.path.insert(0, 'mlh-disasm/tools')
import traverse, disasm
from collections import Counter
rom = open(traverse.ROM_PATH,'rb').read()
names = traverse.load_names()
seeds = set(a for a in names if a>=0x200)
for i in range(0,0x100,4):
    v=int.from_bytes(rom[i:i+4],'big')
    if v%2==0 and 0x200<=v<len(rom): seeds.add(v)
code = traverse.walk(rom, seeds)
labaddrs = sorted(a for a in names if a in code)
print('CODE_INSNS:', len(code), 'LABELED_FNS:', len(labaddrs), flush=True)
PATS = [
  r'move\.w\s+d[0-7],\s*\$[0-9a-fA-F]+\.w$',
  r'move\.l\s+\$[0-9a-fA-F]+\.w,\s*\(a[0-7]\)$',
  r'moveq\s+#\$[0-9a-fA-F]+,\s*d[0-7]$',
  r'nop$', r'rts$',
  r'lea\.l\s+\$[0-9a-fA-F]+\.w,\s*a[0-7]$',
  r'lea\.l\s+-\$[0-9a-fA-F]+\.w,\s*a[0-7]$',
  r'lea\.l\s+\$[0-9a-fA-F]+\.l,\s*a[0-7]$',
  r'lea\.l\s+(-)?\$[0-9a-fA-F]+\(a[0-7]\),\s*a[0-7]$',
  r'clr\.l\s+\(a[0-7]\)\+?$',
  r'clr\.w\s+d[0-7]$',
  r'clr\.w\s+(-)?\$[0-9a-fA-F]+\.w$',
  r'btst\.b\s+#\$\w+,\s*\$[0-9a-fA-F]+\(a[0-7]\)$',
  r'bset\.b\s+#\$\w+,\s*\$[0-9a-fA-F]+\(a[0-7]\)$',
  r'move\.w\s+#\$[0-9a-fA-F]+,\s*d[0-7]$',
  r'move\.w\s+\(a[0-7]\)\+,\s*d[0-7]$',
  r'move\.w\s+d[0-7],\s*-\(a[0-7]\)$',
  r'move\.l\s+a[0-7],\s*-\(a[0-7]\)$',
  r'movea\.l\s+\(a[0-7]\)\+,\s*a[0-7]$',
  r'movea\.l\s+a[0-7],\s*a[0-7]$',
  r'move\.w\s+d[0-7],\s*d[0-7]$',
  r'move\.w\s+(-)?\$[0-9a-fA-F]+\.w,\s*d[0-7]$',
  r'move\.w\s+\(a[0-7]\),\s*d[0-7]$',
  r'move\.w\s+(-)?\$[0-9a-fA-F]+\(a[0-7]\),\s*d[0-7]$',
  r'move\.w\s+d[0-7],\s*(-)?\$[0-9a-fA-F]+\(a[0-7]\)$',
  r'move\.w\s+#\$[0-9a-fA-F]+,\s*(-)?\$[0-9a-fA-F]+\.w$',
  r'move\.w\s+d[0-7],\s*\$[0-9a-fA-F]+\.l$',
  r'move\.w\s+-\$[0-9a-fA-F]+\.w,\s*\$[0-9a-fA-F]+\.l$',
  r'move\.l\s+(-)?\$[0-9a-fA-F]+\.w,\s*d[0-7]$',
  r'move\.l\s+\(a[0-7]\),\s*d[0-7]$',
  r'move\.l\s+(-)?\$[0-9a-fA-F]+\(a[0-7]\),\s*d[0-7]$',
  r'move\.l\s+(-)?\$[0-9a-fA-F]+\.w,\s*\(a[0-7]\)$',
  r'move\.l\s+d[0-7],\s*(-)?\$[0-9a-fA-F]+\(a[0-7]\)$',
  r'move\.l\s+d[0-7],\s*-\(a[0-7]\)$',
  r'move\.l\s+\(a[0-7]\)\+,\s*d[0-7]$',
  r'tst\.(w|b)\s+d[0-7]$',
  r'tst\.(w|b)\s+\(a[0-7]\)$',
  r'tst\.(w|b)\s+(-)?\$[0-9a-fA-F]+(\.w)?(\(a[0-7]\))?$',
  r'cmpi\.b\s+#\$[0-9a-fA-F]+,\s*(-)?\$[0-9a-fA-F]+\(a[0-7]\)$',
  r'cmpi\.w\s+#\$[0-9a-fA-F]+,\s*(-)?\$[0-9a-fA-F]+\.w$',
  r'(bra|bne|beq)\.(b|w)\s+([A-Za-z_][A-Za-z0-9_]*|\$[0-9a-fA-F]+)$',
  r'(jsr|bsr)(\.\w+)?\s+([A-Za-z_][A-Za-z0-9_]*|\$[0-9a-fA-F]+(\.\w+)?)$',
]
RX = [re.compile(p) for p in PATS]
_LSRC=open('mlh-recomp/tools/lift/lift.py').read()
_LP=[]
for _m in re.finditer('re.match'+chr(92)+chr(40)+'r'+chr(39), _LSRC):
    _st=_m.end()
    _en=_LSRC.find(chr(39)+', op)', _st)
    if _en>_st:
        if chr(10) in _LSRC[_st:_en]: continue
        _LP.append(_LSRC[_st:_en])
RX=[re.compile(p) for p in _LP]
RX.append(re.compile('rts$'))
RX.append(re.compile('nop$'))
lf=[]; block=Counter(); ex=Counter()
for a in labaddrs:
    ops=[]; cur=a; ok=True
    while cur in code:
        ins=code[cur]
        mnem,opstr=disasm.norm(ins.mnemonic,ins.op_str)
        opstr=traverse.pctext(cur,ins.size,bytes(ins.bytes),opstr,ins.mnemonic)
        op=('%s %s'%(mnem,opstr)).strip()
        if cur!=a and cur in names:
            break  # fallthrough into next fn: boundary (tail-call rule later)
        if not any(rx.match(op) for rx in RX):
            ok=False; block[op.split()[0]]+=1
            ex[op[:60]]+=1
            break
        ops.append(op)
        mn=ins.mnemonic.split('.')[0]
        if mn in ('rts','rte','rtr'): break
        if mn in ('jmp','bra') and not re.match(r'bra\.', mnem): break
        if mn=='bra': break
        cur+=ins.size
        if len(ops)>400: ok=False; block['TOOLONG']+=1; break
    if ok: lf.append(a)
print('LIFTABLE:', len(lf), '/', len(labaddrs))
print('top blocking mnemonics:')
for k,v in block.most_common(12): print(' ', v, k)
open('scratch/lift-v0/survey.txt','w').write('\n'.join('%x %s'%(a,names[a]) for a in lf)+'\n')
print('wrote scratch/lift-v0/survey.txt')
