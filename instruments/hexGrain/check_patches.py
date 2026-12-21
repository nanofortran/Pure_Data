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
    if name=='switch~':return ('c',),()
    if name=='dac~':return ('s','s'),()
    if name=='soundfiler':return ('c',),('c','c')
    if name=='moses':return ('c','c'),('c','c')
    if name=='clip':return ('c',)*3,('c',)
    if name in ('+~','-~','*~','samphold~'):return ('s','s'),('s',)
    if name=='phasor~':return ('s','c'),('s',)
    if name in ('wrap~','cos~','tabread~','sqrt~'):return ('s',),('s',)
    if name=='tabread4~':return ('s','c'),('s',) # legacy onset inlet
    if name in ('sig~','line~'):return ('c',),('s',)
    if name=='snapshot~':return ('s',),('c',)
    if name=='list' and args and args[0]=='split':return ('c','c'),('c','c','c')
    if name in ('max','-','+','*','/','div','mod','==','f','symbol','spigot','list','delay','metro','tabread'):return ('c','c'),('c',)
    if name=='line':return ('c','c','c'),('c',)
    if name in ('change','int','openpanel','bng','nbx','hsl','cnv','pdcontrol','makefilename'):return ('c',),('c',)
    if name in ('random','until'):return ('c','c'),('c',)
    if name=='tabwrite':return ('c','c'),()
    if name=='list' and args and args[0]=='split':return ('c','c'),('c','c','c')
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
assert len(re.findall(r' regHexLine ',(ROOT/'hexGrain-ui~.pd').read_text()))==6
assert len(re.findall(r' ampHexLine ',(ROOT/'hexGrain-ui~.pd').read_text()))==6
print('4096 castings / all mutation endpoints and curves / 30,000 stereo, Hann and pitched jitter checks passed.')
print('No live Pd runtime or audio/GUI rendering performed.')

# Six fixed line identities, eight voices per line.
assert 'clone hexGrainLine~ 6' in (ROOT/'hexGrainTrain~.pd').read_text()
assert 'clone hexGrainVoice~ 8' in (ROOT/'hexGrainLine~.pd').read_text()
reader=(ROOT/'hexGrainRead~.pd').read_text()
assert 'expr~ pow' not in reader and 'tabread~' not in reader
assert 'pow(2' in (ROOT/'hexGeometry.pd').read_text()
assert 'switch~;' in (ROOT/'hexGrainVoice~.pd').read_text()
assert 'tabread~ \\$2-pitches' not in reader
for trial in range(2000):
    phase=rng.random()
    phases=[(phase+j/48+i/8)%1 for j in range(6) for i in range(8)]
    phases.sort()
    assert all(abs((b-a)-1/48)<1e-12 for a,b in zip(phases,phases[1:]))
    assert abs(sum(.5-.5*math.cos(2*math.pi*p) for p in phases)-24)<1e-11

# Two segments per casting: morph FROM captured fraction to entry,
# then mutate from entry to destination. Validate all states and both fields.
def endpoints(state):
    return float(state in (0,3)),float(state in (0,2))
def morph(start,entry,end,elapsed,transition,mutation,k):
    if elapsed>=transition+mutation:return end
    if transition>0 and elapsed<transition:
        return start+(entry-start)*curve(elapsed/transition,k)
    if mutation>0 and elapsed-transition<mutation:
        return entry+(end-entry)*curve(max(0,elapsed-transition)/mutation,k)
    return end
for _ in range(30000):
    start=rng.random();state=rng.randrange(4)
    entry,end=endpoints(state)
    transition=rng.uniform(1,60000);mutation=rng.uniform(1,60000);k=rng.uniform(-8,8)
    assert math.isclose(morph(start,entry,end,0,transition,mutation,k),start,abs_tol=1e-12)
    assert math.isclose(morph(start,entry,end,transition,transition,mutation,k),entry,abs_tol=1e-12)
    assert math.isclose(morph(start,entry,end,transition+mutation,transition,mutation,k),end,abs_tol=1e-12)
    at=rng.uniform(0,transition+mutation)
    current=morph(start,entry,end,at,transition,mutation,k)
    e2,g2=endpoints(rng.randrange(4))
    assert 0<=current<=1
    assert math.isclose(morph(current,e2,g2,0,transition,mutation,k),current,abs_tol=1e-12)
    # At a mutation boundary the direction remains correct.
    if state==2:assert morph(start,entry,end,transition+mutation/2,transition,mutation,k)>entry
    if state==3:assert morph(start,entry,end,transition+mutation/2,transition,mutation,k)<entry
# Register range and actual shared read-center bounds at both extreme registers.
for _ in range(30000):
    j=rng.randrange(6);hq=rng.random();rq=rng.random()
    # Independent uniform draw; stable probabilities always choose their assigned octave.
    octave=j%3-2+(rng.random()<rq)
    pitch=2*j+hq+12*octave
    assert -24<=pitch<=23
    n=rng.randrange(8,1000000000);sr=rng.uniform(8000,192000);dur=rng.uniform(10,2000)
    span=min(n-4,dur*sr/1000*2**(pitch/12))
    available=n-4-span
    position=rng.random();nominal=(n-4)*position
    center=min(available,nominal)
    radius=min(available,rng.uniform(0,1e4)*sr/1000)
    start=1+rng.uniform(max(0,center-radius),min(available,center+radius))
    assert 1<=start<=n-3 and start+span<=n-3+1e-6
    assert abs(start-1-center)<=radius+1e-6
    if nominal<=available:assert center==nominal
# Base field and octave displacement table.
lo=[2*i+12*(i%3-2) for i in range(6)]
hi=[n+12 for n in lo]
assert lo==[-24,-10,4,-18,-4,10] and hi==[-12,2,16,-6,8,22]
print('48 interleaved phases and normalization / 30,000 interrupted transition and mutation models / 30,000 dedicated-line register/read bounds passed.')

# Variable density and line-local optimized geometry.
# Recomputing geometry only at changed controls is mathematically equivalent
# to generating the original sample-by-sample candidate, prior to latching.
assert 'route size spread density' in (ROOT/'hexGrainTrain~.pd').read_text()
assert 'expr 2/$f1' in (ROOT/'hexGrainLine~.pd').read_text()
assert 'route size source position jitter masterpitch' in (ROOT/'hexLineGeometry.pd').read_text()
assert 'expr~ pow' not in (ROOT/'hexGrainRead~.pd').read_text()
assert 'switch~;' in (ROOT/'hexGrainVoice~.pd').read_text()
for density in range(4,9):
    for _ in range(1000):
        phase=rng.random()
        phases=sorted((phase+i/(6*density)+j/density)%1 for i in range(6) for j in range(density))
        assert len(phases)==6*density
        assert all(math.isclose(b-a,1/(6*density),abs_tol=1e-12) for a,b in zip(phases,phases[1:]))
        for i in range(6):
            hann=sum(.5-.5*math.cos(2*math.pi*((phase+i/(6*density)+j/density)%1)) for j in range(density))
            assert math.isclose(hann*(2/density),1,abs_tol=1e-12)
    assert sum(j<density for j in range(8))*6==6*density

def bounds(raw,n,position,jitter_ms,sr):
    span=min(raw,max(0,n-4))
    avail=max(0,n-4-span)
    center=min(avail,max(0,n-4)*position)
    radius=min(avail,jitter_ms*sr/1000)
    lo=max(0,center-radius);hi=min(avail,center+radius)
    return (span,1+(lo+hi)*.5,(hi-lo)*.5)

for _ in range(50000):
    line=rng.randrange(6);master=rng.uniform(-36,36);q=rng.random();prob=rng.choice([0.,1.,rng.random()])
    n=rng.randrange(8,1000000000);sr=rng.uniform(8000,192000);size=rng.uniform(10,2000)
    pos=rng.random();jitter=rng.uniform(0,10000)
    central=2*line+12*(line%3-2)+q+master
    ratio=2**(central/12)
    raw=size*sr/1000*ratio
    lower=bounds(raw,n,pos,jitter,sr);upper=bounds(raw*2,n,pos,jitter,sr)
    noise=rng.uniform(-1,1);threshold=-2 if prob<=0 else 2 if prob>=1 else 2*prob-1
    upper_choice=int(noise<threshold)
    if prob==0:assert upper_choice==0
    if prob==1:assert upper_choice==1
    selected=[a+upper_choice*(b-a) for a,b in zip(lower,upper)]
    expected=bounds(raw*(2 if upper_choice else 1),n,pos,jitter,sr)
    assert all(math.isclose(a,b,rel_tol=1e-12,abs_tol=1e-7) for a,b in zip(selected,expected))
    span,center,radius=selected
    start=center+rng.uniform(-1,1)*radius
    assert 1-1e-6<=start and start+span<=n-3+1e-6
    # Master offset multiplies each rate by the same factor and does not change intervals.
    unshifted=2**((central-master)/12)
    assert math.isclose(ratio/unshifted,2**(master/12),rel_tol=1e-12)
    assert math.isclose((2**((central+12)/12))/ratio,2,rel_tol=1e-12)
print('Densities 4–8: active counts, even phase spacing, and gain checks passed.')
print('50,000 control-rate geometry equivalence, jitter, octave and master-pitch checks passed.')

# Third independent field and one gain ramp per complete train.
engine=(ROOT/'hexGrainTrain~.pd').read_text()
assert engine.count(' hexMorphField ')==3
assert engine.count(' castYarrow;')==3
assert 'route castharm castreg castamp' in engine
assert 'route size spread density mastervolume' in engine
assert 'hexLineAmplitude' in (ROOT/'hexGrainLine~.pd').read_text()
assert 'hexLineAmplitude' not in (ROOT/'hexGrainVoice~.pd').read_text()
def linear_gain(q,low,high):
    low,high=sorted((low,high))
    return high+(low-high)*q
for _ in range(30000):
    low,high=rng.random(),rng.random()
    start=rng.random();state=rng.randrange(4);e,f=endpoints(state)
    tr=rng.uniform(1,60000);mu=rng.uniform(1,60000);k=rng.uniform(-8,8)
    current=morph(start,e,f,rng.uniform(0,tr+mu),tr,mu,k)
    value=linear_gain(current,low,high)
    assert min(low,high)-1e-12<=value<=max(low,high)+1e-12
    # Stable endpoints and changing directions
    assert math.isclose(linear_gain(0,low,high),max(low,high),abs_tol=1e-12)
    assert math.isclose(linear_gain(1,low,high),min(low,high),abs_tol=1e-12)
    if state==2:assert linear_gain(f,low,high)<=linear_gain(e,low,high)
    if state==3:assert linear_gain(f,low,high)>=linear_gain(e,low,high)
    # Capture on a new casting: amplitude is continuous for unchanged bounds.
    ne,nf=endpoints(rng.randrange(4))
    assert math.isclose(linear_gain(morph(current,ne,nf,0,tr,mu,k),low,high),value,abs_tol=1e-12)
    master=rng.random()
    assert 0<=master*value<=1+1e-12
print('30,000 amplitude and master-volume simulations passed.')
# Enumerate the actual split-and-count method bundled with the three casters.
from fractions import Fraction
from collections import defaultdict
dist={49:Fraction(1)}
def rem(n):
    while n>4:n-=4
    return n
for step in range(3):
    next_dist=defaultdict(Fraction)
    for n,p in dist.items():
        cuts=list(range(2,2+4*((n-2)//4)))
        for l in cuts:
            r=n-l-1
            removed=1+rem(l)+rem(r)
            assert removed in ((5,9) if step==0 else (4,8))
            next_dist[n-removed]+=p/len(cuts)
    dist=next_dist
assert {n//4:p for n,p in sorted(dist.items())}=={6:Fraction(1,16),7:Fraction(5,16),8:Fraction(7,16),9:Fraction(3,16)}
print('Bundled yarrow algorithm: conventional line probabilities verified by enumerating physical cuts.')
