"""Static Pd graph and independent sequencer model checks (not Pd execution)."""
from pathlib import Path
from itertools import product
import re
import random
from fractions import Fraction
from collections import defaultdict
ROOT=Path(__file__).resolve().parent
def parse(path):
    stack=[]
    for ln,line in enumerate(path.read_text().splitlines(),1):
        assert line.endswith(';'),(path.name,ln,line)
        assert not re.search(r'(?<!\\)[;,]',line[:-1]),(path.name,ln,line)
        if line.startswith('#N canvas '): stack.append({'nodes':[],'wires':[]})
        elif line.startswith('#X restore '):
            sub=stack.pop();stack[-1]['nodes'].append(('sub',sub))
        elif line.startswith('#X connect '):
            stack[-1]['wires'].append(tuple(map(int,re.findall(r'\d+',line))))
        elif line.startswith(('#X obj ','#X msg ','#X floatatom ','#X text ','#X array ')):
            stack[-1]['nodes'].append(('node',line))
        elif line.startswith(('#X coords ','#A ')):pass
        else:raise ValueError((path,line))
    assert len(stack)==1
    return stack[0]
graphs={f.stem:parse(f) for f in ROOT.glob('*.pd') if f.stem.startswith(('hexSeq','yarrow')) or f.stem in ('castYarrow','bits2int')}
def signature(canvas):
    ins=outs=0
    for typ,x in canvas['nodes']:
        if typ=='node' and x.startswith('#X obj '):
            ins+=x.endswith(' inlet;')
            outs+=x.endswith(' outlet;')
    return ins,outs
def ports(entry):
    typ,line=entry
    if typ=='sub':return signature(line)
    if line.startswith(('#X text ','#X array ')):return 0,0
    if line.startswith(('#X msg ','#X floatatom ')):return 1,1
    name,*args=re.findall(r'(?:\\.|[^\s])+',line.rstrip(';'))[4:]
    if name in graphs:return signature(graphs[name])
    if name=='expr':return max([int(x) for x in re.findall(r'\$f(\d+)',line)] or [1]),1
    if name in ('route','sel'):return 1 if name=='route' else 2,len(args)+1
    if name in ('t','unpack'):return 1,len(args)
    if name=='pack':return len(args),1
    if name in ('inlet','r','loadbang'):return 0,1
    if name in ('outlet','s','print','cnv'):return 1,0
    if name in ('v','tabread','tgl','bng','nbx','hsl'):return 1,1
    if name in ('moses',):return 2,2
    if name=='clip':return 3,1
    if name in ('f','+','-','/','!=','spigot','random','until','metro','delay'):return 2,1
    if name=='tabwrite':return 2,0
    if name=='list':
        if args and args[0]=='split':return 2,3
        if args and args[0]=='store':return 2,2
        if args and args[0] in ('length','trim'):return 1,1
        return 2,1
    if name=='array':
        if args[0]=='define':return 1,1
        if args[0]=='size':return 1,1
        if args[0]=='get':return 3,1
        if args[0]=='set':return 2,0
    raise ValueError(line)
def validate(canvas):
    nodes=canvas['nodes']
    for a,ao,b,bi in canvas['wires']:
        assert 0<=a<len(nodes) and 0<=b<len(nodes),(a,ao,b,bi)
        _,outs=ports(nodes[a]);ins,_=ports(nodes[b])
        assert 0<=ao<outs and 0<=bi<ins,(nodes[a],ao,nodes[b],bi)
    for tag,sub in nodes:
        if tag=='sub':validate(sub)
for name,g in sorted(graphs.items()):
    validate(g)
    print(name+'.pd: static graph/port checks passed')

TABLE=(12,31,44,27,58,17,4,23)
def pitch(idx,state,direction,mode=0,root=60,registers=1,table=TABLE):
    parity=direction if mode==0 else int(state in (0,2))
    n=table[4*parity+state]
    return root+2*(n%6)+parity+12*((n//6)%registers)

def traversal(states, direction=0,mode=0,root=60,registers=1):
    """Reference model of a complete collective, no recast included."""
    a=list(states); n=len(a)
    assert n>=1
    remaining=sum(x>=2 for x in a)
    j=0 if direction==0 else n-1
    for _ in range(n*(remaining+1)+1):
        raw=a[j]; note=pitch(j,raw,direction,mode,root,registers)
        if raw>=2:
            a[j]=3-raw
            direction=1-direction
            remaining-=1
        pending=int(remaining==0 and j==(n-1 if direction==0 else 0))
        assert n>7 or remaining==sum(x>=2 for x in a)
        yield (j,raw,a[j],direction,note,remaining,pending)
        if pending:return
        j=(j+1-2*direction)%n
    raise AssertionError('collective failed to reach stasis')

case=[1,2,0,3,1,0]
expected=[(0,1,1,0,62,2,0),(1,2,1,1,64,1,0),(0,1,1,1,71,1,0),
          (5,0,0,1,69,1,0),(4,1,1,1,71,1,0),(3,3,0,0,71,0,0),
          (4,1,1,0,62,0,0),(5,0,0,0,60,0,1)]
assert list(traversal(case))==expected,list(traversal(case))
assert [x[4] for x in traversal(case,mode=1)]==[62,69,62,69,62,66,62,69]
assert list(traversal([2]))==[(0,2,1,1,64,0,1)]
tested=0
for n in range(1,8):
    for a in product(range(4),repeat=n):
        for d in (0,1):
            steps=list(traversal(a,d))
            assert steps[-1][-1]==1 and steps[-1][-2]==0
            assert sum(x[1]>=2 for x in steps)==sum(x>=2 for x in a)
            assert all(0<=s[0]<n for s in steps)
            assert sum(x[-1] for x in steps)==1
            if not any(x>=2 for x in a):
                assert len(steps)==n
            tested+=1
rng=random.Random(42)
for n in [8,32,64,128,1024]:
    for _ in range(10):
        a=[rng.randrange(4) for _ in range(n)]
        assert list(traversal(a,rng.randrange(2)))[-1][-1]==1
for reg,root,n,raw,d,mode in product(range(1,5),[0,60,80],range(64),range(4),range(2),range(2)):
    note=pitch(0,raw,d,mode,root,reg,(n,)*8)
    assert 0<=note<=127
    assert (note-root)%12==2*(n%6)+(d if mode==0 else int(raw in (0,2)))
    assert note==pitch(17,raw,d,mode,root,reg,(n,)*8)
# Structural check: pitch calculation is a state lookup rather than an index scan.
g=graphs['hexSeq-step']
lookup=next(i for i,(tag,line) in enumerate(g['nodes']) if tag=='node' and 'hexSeq-pitchLookup' in line)
sources=[g['nodes'][a][1] for a,ao,b,bi in g['wires'] if b==lookup]
assert len(sources)==1 and r'v \$0-raw;' in sources[0]
assert any('tabread' in line and 'pitchTable' in line for tag,line in graphs['hexSeq-pitchLookup']['nodes'] if tag=='node')
# Yarrow algorithm: enumerate the eligible physical cut choices.
dist={49:Fraction(1)}
for _ in range(3):
    nxt=defaultdict(Fraction)
    for n,prob in dist.items():
        cuts=range(2,2+4*((n-2)//4))
        for left in cuts:
            right=n-left
            l=1+(left-1)%4; r=1+(right-2)%4
            nxt[n-1-l-r]+=prob/len(cuts)
    dist=nxt
assert {n//4:p for n,p in dist.items()}=={6:Fraction(1,16),7:Fraction(5,16),8:Fraction(7,16),9:Fraction(3,16)}
print(f'{tested:,} exhaustive small-collective traversals, 50 larger traversals, MIDI bounds, pitch class and yarrow checks passed.')
print('This validates patch wiring and the independent reference model, not Pd runtime or GUI behavior.')
