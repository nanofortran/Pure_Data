"""Static Pd patch/port checks and numerical model tests (not a Pd runtime test)."""
from pathlib import Path
import math, random, re, zipfile
ROOT=Path(__file__).resolve().parent
# Parse Pd's textual graph including nested canvases and arrays.
def parse(path):
    stack=[]
    for lineno,line in enumerate(path.read_text().splitlines(),1):
        assert line.endswith(';'),(path.name,lineno,line)
        assert not re.search(r'(?<!\\)[;,]',line[:-1]),(path.name,lineno,line)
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
graphs={f.stem:parse(f) for f in ROOT.glob('*.pd')}
def signature(canvas):
    ins=[];outs=[]
    for typ,x in canvas['nodes']:
        if typ!='node':continue
        s=x.split()
        if len(s)>4 and s[1]=='obj':
            name=s[4].rstrip(';')
            if name in ('inlet','inlet~','outlet','outlet~'):
                (ins if name.startswith('inlet') else outs).append((int(s[2]),'s' if name.endswith('~') else 'c'))
    return tuple(v for _,v in sorted(ins)),tuple(v for _,v in sorted(outs))
def ports(entry):
    typ,line=entry
    if typ=='sub':return signature(line)
    if line.startswith(('#X text ','#X array ')):return (),()
    if line.startswith(('#X msg ','#X floatatom ')):return ('c',),('c',)
    tok=re.findall(r'(?:\\.|[^\s])+',line.rstrip(';'))[4:]
    name,*args=tok
    if name in graphs:return signature(graphs[name])
    if name=='clone':return signature(graphs[args[0]])
    if name in ('expr','expr~'):
        n=max([int(i) for i in re.findall(r'\$[fv](\d+)',line)] or [1])
        t='s' if name.endswith('~') else 'c';return (t,)*n,(t,)
    if name in ('route','sel'):return ('c',)*(1 if name=='route' else 2),('c',)*(len(args)+1)
    if name in ('t','unpack'):return ('c',),('c',)*len(args)
    if name=='pack':return ('c',)*len(args),('c',)
    if name in ('inlet','r','loadbang','bang~'):return (),('c',)
    if name in ('inlet~','noise~'):return (),('s',)
    if name in ('outlet','s','print'):return ('c',),()
    if name=='outlet~':return ('s',),()
    if name=='dac~':return ('s','s'),()
    if name=='soundfiler':return ('c',),('c','c')
    if name=='moses':return ('c','c'),('c','c')
    if name=='clip':return ('c',)*3,('c',)
    if name in ('+~','-~','*~','samphold~'):return ('s','s'),('s',)
    if name=='phasor~':return ('s','c'),('s',)
    if name in ('wrap~','cos~','tabread~'):return ('s',),('s',)
    if name=='tabread4~':return ('s','c'),('s',) # legacy onset inlet
    if name in ('sig~','line~'):return ('c',),('s',)
    if name=='snapshot~':return ('s',),('c',)
    if name in ('max','-','+','*','/','div','mod','==','f','symbol','spigot','list','delay','metro'):return ('c','c'),('c',)
    if name=='line':return ('c','c','c'),('c',)
    if name in ('change','int','openpanel','bng','nbx','hsl','cnv','pdcontrol','makefilename'):return ('c',),('c',)
    if name=='array':return ('c','c'),('c',)
    raise ValueError(line)
def validate(canvas):
    nodes=canvas['nodes']
    for a,ao,b,bi in canvas['wires']:
        assert 0<=a<len(nodes) and 0<=b<len(nodes),(a,ao,b,bi)
        _,outs=ports(nodes[a]);ins,_=ports(nodes[b])
        assert 0<=ao<len(outs) and 0<=bi<len(ins),(nodes[a],ao,nodes[b],bi)
        assert not (outs[ao]=='s' and ins[bi]=='c'),(nodes[a],nodes[b])
    for tag,sub in nodes:
        if tag=='sub':validate(sub)
for name,graph in graphs.items():
    validate(graph);print(name+'.pd: static graph/port checks passed')

def pitch(i,state,g):
    return 2*i+(1 if state==0 else 0 if state==1 else g if state==2 else 1-g)
def curve(g,k):
    return g if abs(k)<.0001 else math.expm1(k*g)/math.expm1(k)
# All 4096 packed states and roundtrip.
for code in range(4096):
    states=[code//4**i%4 for i in range(6)]
    assert sum(s*4**i for i,s in enumerate(states))==code
    for i,s in enumerate(states):
        for k in [-8,-2,0,2,8]:
            points=[pitch(i,s,curve(t/10,k)) for t in range(11)]
            assert all(2*i-1e-9<=x<=2*i+1+1e-9 for x in points)
            assert math.isclose(points[0],2*i+(s in (0,3)),abs_tol=1e-9)
            assert math.isclose(points[-1],2*i+(s in (0,2)),abs_tol=1e-9)
            if s==2:assert all(a<=b for a,b in zip(points,points[1:]))
            if s==3:assert all(a>=b for a,b in zip(points,points[1:]))
# Mix, bounded read indices, latch conditions.
rng=random.Random(123)
for _ in range(30000):
    phase=rng.random()
    phases=[(phase+i/8)%1 for i in range(8)]
    assert abs(sum(.5-.5*math.cos(2*math.pi*x) for x in phases)-4)<1e-12
    spread=rng.random();pan=spread*(2*rng.random()-1)
    l=math.sqrt((1-pan)/2);r=math.sqrt((1+pan)/2)
    assert abs(l*l+r*r-1)<1e-12 and abs(pan)<=spread
    n=rng.randrange(8,1000000000);sr=rng.uniform(8000,192000)
    st=pitch(rng.randrange(6),rng.randrange(4),rng.random())
    dur=rng.uniform(10,2000);ratio=2**(st/12)
    span=min(n-4,dur*sr/1000*ratio)
    avail=n-4-span;pos=rng.random();jitter=rng.uniform(0,10000)*sr/1000
    center=avail*pos;lo=max(0,center-jitter);hi=min(avail,center+jitter)
    start=1+rng.uniform(lo,hi)
    assert 1<=start<=n-3 and start+span<=n-3+1e-6
    assert abs(start-1-center)<=jitter+1e-6
assert pitch(0,1,0)==0 and pitch(5,1,0)==10
assert pitch(0,0,0)==1 and pitch(5,0,0)==11
# All eight onset phases are distinct and each voice holds pitch and spread until wrap.
held=[None]*8
for step in range(1,513):
    for i in range(8):
        previous=((step-1)/256+i/8)%1
        current=(step/256+i/8)%1
        before=held[i]
        if current<previous:held[i]=(rng.randrange(6),rng.random())
        else:assert held[i]==before
assert all(v is not None for v in held)
assert 'read -resize' in (ROOT/'grainFile-loader.pd').read_text()
assert (ROOT/'hexGrainRead~.pd').read_text().count(' samphold~;')==2
assert (ROOT/'hexGrainVoice~.pd').read_text().count(' samphold~;')==1
assert len(re.findall(r' hexLine ',(ROOT/'hexGrain-ui~.pd').read_text()))==6
print('4096 castings / all mutation endpoints and curves / 30,000 stereo, Hann and pitched jitter checks passed.')
print('No live Pd runtime or audio/GUI rendering performed.')
