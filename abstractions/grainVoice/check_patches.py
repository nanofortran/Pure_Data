"""Static patch structure and numerical checks. No live Pd runtime."""
from pathlib import Path
import re,math,random
root=Path(__file__).resolve().parent
def arity(line):
    if isinstance(line,tuple): return line
    if line.startswith(('#X text ','#X array ')):return 0,0
    if line.startswith(('#X msg ','#X floatatom ')):return 1,1
    tok=re.findall(r'(?:\\.|[^\s])+',line.rstrip(';'))[4:]
    k,*args=tok
    if k in ('expr','expr~'):
        return max([int(n) for n in re.findall(r'\$[fv](\d+)',line)] or [1]),1
    if k in ('route','moses'):return (1,len(args)+1) if k=='route' else (2,2)
    if k=='t':return 1,len(args)
    if k=='pack':return len(args),1
    if k=='unpack':return 1,len(args)
    if k in ('inlet','inlet~','r','loadbang','bang~','noise~'):return 0,1
    if k in ('outlet','outlet~','s','print'):return 1,0
    if k=='dac~':return 2,0
    if k=='soundfiler':return 1,2
    if k in ('grainTrain~','grainVoice~','grainTrain-ui~','clone'):return 1,1
    if k in ('grainRead~',):return 2,1
    if k=='grainStart~':return 5,1
    if k=='grainFile-loader':return 1,2
    if k in ('clip','clip~'):return 3,1
    if k in ('+~','-~','*~','min~','max~','max','-','*','/','phasor~','f','symbol','list','samphold~','delay'):return 2,1
    if k=='tabread4~':return 2,1
    if k in ('sig~','wrap~','cos~','line~','snapshot~','change','openpanel','bng','nbx','hsl','tgl','array'):return 1,1
    raise ValueError(line)
def check_canvas(c):
    n,con=c
    for a,ao,b,bi in con:
        assert 0<=a<len(n) and 0<=b<len(n),(a,ao,b,bi,n)
        ai,no=arity(n[a]);ni,bo=arity(n[b])
        assert 0<=ao<no and 0<=bi<ni,(a,ao,b,bi,n[a],n[b])
    return (sum(isinstance(l,str) and re.search(r' inlet~?;',l)!=None for l in n),
            sum(isinstance(l,str) and re.search(r' outlet~?;',l)!=None for l in n))
def check_file(path):
    stack=[]
    for l in path.read_text().splitlines():
        if l.startswith('#N canvas '):stack.append(([],[]))
        elif l.startswith('#X restore '):
            ports=check_canvas(stack.pop())
            stack[-1][0].append(ports)
        elif l.startswith('#X connect '):
            stack[-1][1].append(tuple(map(int,re.findall(r'\d+',l))))
        elif l.startswith(('#X obj ','#X msg ','#X floatatom ','#X text ','#X array ')):stack[-1][0].append(l)
        elif l.startswith(('#X coords ','#A ')):continue
        else:raise ValueError(l)
    assert len(stack)==1
    check_canvas(stack[0]);print(path.name,'canvas/connection arities valid')
for p in sorted(root.glob('*.pd')):check_file(p)
rng=random.Random(7)
for _ in range(20000):
    phase=rng.random();n=rng.randrange(8,16777217);size=rng.uniform(10,2000);sr=rng.uniform(8000,192000)
    pos=rng.random();span=min(n-4,size*sr/1000);start=1+pos*(n-4-span)
    phases=[(phase+i/8)%1 for i in range(8)]
    assert all(0<=p<1 for p in phases)
    assert all(1<=start+p*span<=n-3 for p in phases)
    assert abs(sum(.5-.5*math.cos(2*math.pi*p) for p in phases)-4)<1e-12
# Every voice adopts a new position at its next wrap, with staggered
# boundaries. This explicitly models sample-and-hold rather than changing all
# sounding grains at one instant.
for _ in range(500):
    phase0=rng.random();dt=1/256;prev=[(phase0+i/8)%1 for i in range(8)]
    active=[0]*8;events=[]
    for j in range(1,257):
        phases=[(phase0+j*dt+i/8)%1 for i in range(8)]
        for i,(a,b) in enumerate(zip(prev,phases)):
            if b<a:
                active[i]=1;events.append((j,i))
        prev=phases
    assert len(events)==8 and all(active)
    steps=sorted(j for j,i in events)
    assert all(b-a==32 for a,b in zip(steps,steps[1:]))
ui=(root/'grainTrain-ui~.pd').read_text()
assert '#X coords 0 0 1 1 520 250 2 10 10;' in ui
assert 'array \\$0-sample' in ui
assert ui.count('\\$0-position-in \\$0-position-set')==2
assert 'grainFile-loader \\$0-sample' in ui
assert 'grainTrain~ \\$0-sample' in ui
assert (root/'grainRead~.pd').read_text().count(' samphold~;')==2
print('20,000 Hann/read-index checks and 500 staggered position-latch simulations passed.')

# Large-file check: standard Pd float signals are IEEE float32; the onset
# inlet and relative ramp are added as double inside current tabread4~.
import struct
f32=lambda x: struct.unpack('f',struct.pack('f',x))[0]
for onset in (2**24, 2**26, 10**8, 10**9):
    relative=[f32(j*0.25) for j in range(512)]
    old=[f32(f32(onset)+r) for r in relative]
    split=[float(f32(onset))+float(r) for r in relative]
    assert len(set(old))<len(old)
    assert len(set(split))==len(split)
    assert all(b-a==0.25 for a,b in zip(split,split[1:]))
loader=(root/'grainFile-loader.pd').read_text()
assert 'list prepend read -resize;' in loader
assert '-maxsize' not in loader
graph=(root/'grainRead~.pd').read_text().splitlines()
nodes=[l for l in graph if l.startswith('#X ') and not l.startswith('#X connect ')]
wires=[tuple(map(int,re.findall(r'\d+',l))) for l in graph if l.startswith('#X connect ')]
lookup=next(i for i,l in enumerate(nodes) if 'tabread4~' in l and l.startswith('#X obj '))
assert any(b==lookup and bi==1 and 'r \\$0-onset' in nodes[a] for a,ao,b,bi in wires)
assert any(b==lookup and bi==0 and '+~' in nodes[a] for a,ao,b,bi in wires)
assert all('~ ' not in nodes[a].split(' ',4)[-1] and not nodes[a].endswith('~;') for a,ao,b,bi in wires if b==lookup and bi==1)
assert any('snapshot~' in l for l in nodes) and any('bang~' in l for l in nodes)
print('Long-file simulation: local quarter-sample increments preserved at offsets up to one billion samples.')

# Validate textual serialization: a bare second semicolon or comma would
# split a Pd statement. This specifically catches the reported 'eight' error.
for f in root.glob('*.pd'):
    for lineno,line in enumerate(f.read_text().splitlines(),1):
        assert line.endswith(';'),(f.name,lineno)
        for m in re.finditer(r'[;,]',line[:-1]):
            i=m.start()-1;n=0
            while i>=0 and line[i]==chr(92):n+=1;i-=1
            assert n%2,(f.name,lineno,line)
# Simulate the block-rate onset correction. Onsets always arrive as control
# floats; the signal delta compensates for a newly latched start until the
# next block's snapshot changes the control onset.
for _ in range(10000):
    start=f32(rng.uniform(1,1e9)); offset=f32(rng.uniform(0,192000))
    base=start
    combined=float(base)+f32(f32(start-base)+offset)
    assert combined==float(start)+float(offset)
    previous=f32(start-256)
    combined2=float(previous)+f32(f32(start-previous)+offset)
    assert abs(combined2-(float(start)+float(offset)))<=.02
print('Legacy onset inlet, statement separators, and block-relative read math checked.')
# Per-grain jitter is a random start within the intersection of the
# bipolar requested range and the legal start interval.
def jstart(n,span,pos,sr,ms,u):
    avail=max(0,n-4-span)
    center=avail*pos
    radius=min(avail,max(0,ms)*sr/1000)
    lo=max(0,center-radius);hi=min(avail,center+radius)
    return 1+lo+u*(hi-lo)
for _ in range(30000):
    n=rng.randrange(8,1000000000);sr=rng.uniform(8000,192000)
    size=rng.uniform(10,2000)
    span=min(n-4,sr*size/1000)
    pos=rng.choice((0.,1.,rng.random()))
    ms=rng.choice((0.,rng.uniform(0,5000),1e12))
    x=jstart(n,span,pos,sr,ms,rng.random())
    center=1+(n-4-span)*pos
    assert 1<=x<=n-3-span+1e-7
    assert abs(x-center)<=ms*sr/1000+1e-6
    assert abs(x+span)<=n-3+1e-7
    if ms==0:assert math.isclose(x,center,abs_tol=1e-8)
# Verify zero jitter and 100ms at the center, as well as boundaries.
n=441000;sr=44100;span=4410;center=1+(n-4-span)*.5
assert math.isclose(jstart(n,span,.5,sr,100,0),center-4410)
assert math.isclose(jstart(n,span,.5,sr,100,1),center+4410)
assert jstart(n,span,0,sr,100,0)==1
assert jstart(n,span,1,sr,100,1)==n-3-span
# At every grain wrap the random candidate is latched. Independent draws
# for each clone remain unchanged until that voice's following wrap.
held=[jstart(n,span,.5,sr,100,rng.random()) for i in range(8)]
assert len(set(held))==8
for t in range(1,257):
    for i in range(8):
        prev=((t-1)/256+i/8)%1;now=(t/256+i/8)%1
        old=held[i];candidate=jstart(n,span,.5,sr,100,rng.random())
        if now<prev:
            held[i]=candidate
            assert held[i]!=old
        else:
            assert held[i]==old
reader=(root/'grainRead~.pd').read_text().splitlines()
ns=[x for x in reader if x.startswith('#X ') and not x.startswith('#X connect ')]
cs=[tuple(map(int,re.findall(r'\d+',x))) for x in reader if x.startswith('#X connect ')]
start_obj=next(i for i,l in enumerate(ns) if l.endswith(' grainStart~;'))
assert any(a==start_obj and bi==0 and 'samphold~' in ns[b] for a,ao,b,bi in cs)
assert (root/'grainStart~.pd').read_text().count(' noise~;')==1
assert 'route size position source jitter;' in '\n'.join(reader)
assert 'route size position jitter;' in ui
assert 'jitter-in' in ui and 'jitter-set' in ui
print('30,000 jitter interval/edge tests and eight independent grain-boundary latch checks passed.')
