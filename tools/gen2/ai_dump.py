"""Print a range of SLUS_200.14's code without nops or register saves.

Usage: llvm-objdump -d --mcpu=mips3 SLUS_200.14 > /tmp/ac2.s; python3 ai_dump.py START END (hex).
"""
import re,sys
L=open(sys.argv[3] if len(sys.argv) > 3 else '/tmp/ac2.s').read().splitlines()
idx={}
for i,l in enumerate(L):
    m=re.match(r'\s+([0-9a-f]+):',l)
    if m: idx[int(m.group(1),16)]=i
def show(a,b):
    out=[]
    for x in range(a,b,4):
        if x not in idx: continue
        l=L[idx[x]]
        ins=l.split('\t',2)[-1] if '\t' in l else l
        parts=l.split('\t')
        txt=' '.join(parts[1:]) if len(parts)>1 else l
        if txt.strip()=='nop': continue
        if re.match(r'(sd|ld) \$(1[6-9]|2[0-3]|ra|fp), 0x[0-9a-f]+\(\$sp\)',txt.strip()): continue
        if re.match(r'(swc1|lwc1) \$f2[0-9], 0x[0-9a-f]+\(\$sp\)',txt.strip()): continue
        txt=re.sub(r' <\.text\+0x[0-9a-f]+>','',txt)
        out.append('%x: %s'%(x,txt))
    print('\n'.join(out))
show(int(sys.argv[1],16),int(sys.argv[2],16))
