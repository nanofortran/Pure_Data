"""Checks patch wiring and DSP calculations; not a Pd runtime test."""
from pathlib import Path
import re, math, random, wave
root=Path(__file__).resolve().parent
def parse_canvases(lines):
    stack=[];done=[]
    for l in lines:
        if l.startswith('#N canvas '):stack.append(([],[]))
        elif l.startswith('#X restore '):
            nodes,wires=stack.pop();done.append((nodes,wires))
            ports=(sum(isinstance(x,str) and bool(re.search(r' inlet~?;$',x)) for x in nodes),sum(isinstance(x,str) and bool(re.search(r' outlet~?;$',x)) for x in nodes))
            stack[-1][0].append(ports)
        elif l.startswith('#X connect '):stack[-1][1].append(l)
        elif l.startswith(('#X obj ','#X msg ','#X text ','#X floatatom ')):stack[-1][0].append(l)
    assert len(stack)==1
    return done+stack
for f in root.glob('*.pd'):
    def arities(line):
        if isinstance(line,tuple):return line
        if line.startswith("#X text "):return (0,0)
        if line.startswith(("#X msg ","#X floatatom ")):return (1,1)
        toks=line.rstrip(';').split()[4:]
        kind=toks[0]; args=toks[1:]
        if kind in ('expr','expr~'):
            count=max([int(v) for v in re.findall(r'\$[fv](\d+)',line)] or [1])
            return count,1
        if kind in ('route','sel'):return 1,len(args)+1
        if kind=='t':return 1,len(args)
        if kind=='pack':return len(args),1
        if kind=='unpack':return 1,len(args)
        if kind in ('inlet','inlet~','loadbang','r','noise~'):return 0,1
        if kind in ('outlet','outlet~','print','s'):return 1,0
        if kind in ('dac~',):return 2,0
        if kind=='soundfiler':return 1,2
        if kind=='windFlow~':return 1,6
        if kind=='windFlow-drift':return 3,1
        if kind=='line':return 2,1
        if kind=='windFlow-head~':return 5,2
        if kind=='windFlow-adsr~':return 1,2
        if kind in ('windFlow-curve~','windFlow-hex~','windFlow-hexpitch~'):return 1,1
        if kind in ('clone','windFlow-voice~'):return 2,4
        if kind=='switch~':return 1,0
        if kind in ('change','>','-','*','!=','==','mod'):return 2,1
        if kind=='clip~':return 3,1
        if kind=='/':return 2,1
        if kind in ('spigot','moses','+','+~','-~','*~','max~','min~','samphold~','f','delay','metro','phasor~','random','list'):
            return 2,(2 if kind=='moses' else 1)
        if kind=='clip':return 3,1
        if kind=='array':return 1,1
        if kind in ('abs','int','tabread~','line~','vline~','wrap~','cos~','sig~','tabread4~','symbol','openpanel','env~','snapshot~','tgl'):return 1,1
        raise ValueError(line)
    for nodes,wires in parse_canvases(f.read_text().splitlines()):
        for line in wires:
            a,ao,b,bi=map(int,re.findall(r'\d+',line))
            assert a<len(nodes) and b<len(nodes),line
            ai,an=arities(nodes[a]);bn,bo=arities(nodes[b])
            assert ao<an and bi<bn,(line,nodes[a],nodes[b])
    print(f'{f.name}: all canvas connection arities valid')
rng=random.Random(137)
hann=lambda x: 0.5-0.5*math.cos(2*math.pi*(x%1))
for _ in range(40000):
    ph=rng.random()
    assert abs(hann(ph)+hann(ph+.5)-1)<1e-12
    assert abs(hann(ph+.25)+hann(ph+.75)-1)<1e-12
    frames=rng.randrange(8,16777217); sr=rng.choice((22050,44100,48000,96000))
    pos=rng.random(); size=rng.uniform(10,2000); pitch=rng.uniform(-48,48)
    span=min(max(0,frames-4),size*sr*2**(pitch/12)/1000)
    start=1+pos*max(0,frames-4-span)
    for direction in (-1,1):
        read_start=start+(span if direction<0 else 0)
        index=read_start+ph*span*direction
        assert 1<=index<=frames-3+1e-8
    scan=rng.uniform(-4,4)
    initial=rng.random()
    assert 0<=(initial+scan*rng.random())%1<1
    for base,variance,lo,hi,multiply in [(rng.random(),.5,0,1,False),(rng.uniform(-36,36),12,-36,36,False),(size,.25,10,2000,True),(rng.uniform(2,60000),.35,2,60000,True),(scan,.12,-4,4,False)]:
        radius=base*variance if multiply else variance
        low=max(lo,base-radius); high=min(hi,base+radius)
        value=low+rng.random()*(high-low)
        assert lo<=value<=hi and low<=value<=high
print("40,000 randomized checks: bidirectional interpolation bounds, scan wrap, complementary Hann pairs and gesture ranges passed")
for n in range(1,65):
    for _ in range(30):
        phase=rng.random()
        sums=[0.,0.]
        total=[0.,0.]
        for i in range(n):
            odd_center=n%2==1 and i==n-1
            pan=(math.sqrt(.5),math.sqrt(.5)) if odd_center else ((1,0) if i%2==0 else (0,1))
            win=hann(phase+i/n)
            for c in range(2):
                weight=win*pan[c]
                sums[c]+=rng.uniform(-1,1)*weight
                total[c]+=weight
        for c in range(2):
            assert abs(sums[c]/max(1,total[c]))<=1+1e-10
        if n>=2:
            assert abs(sum(hann(phase+i/n) for i in range(n))-n/2)<1e-10
for _ in range(20000):
    total=rng.uniform(1,120000)
    sustain_pct=rng.uniform(0,100)
    weights=[rng.uniform(0,60000) for i in range(3)]
    if rng.random()<.02:weights=[0,0,0]
    rem=total*(1-sustain_pct/100)
    a,d,r=(rem*w/sum(weights) for w in weights) if sum(weights) else (rem/3,)*3
    sustain_time=total*sustain_pct/100
    assert abs(a+d+sustain_time+r-total)<1e-8
    assert abs(total-r-(a+d+sustain_time))<1e-8
    velocity=rng.random();level=velocity*rng.random();start=rng.random()
    def amp(af,df,rf):return start+(velocity-start)*af+(level-velocity)*df-level*rf
    assert abs(amp(0,0,0)-start)<1e-10
    assert abs(amp(1,0,0)-velocity)<1e-10
    assert abs(amp(1,1,0)-level)<1e-10
    assert abs(amp(1,1,1))<1e-10
    k=rng.uniform(-8,8)
    def expcurve(x):return x if abs(k)<.0001 else math.expm1(k*x)/math.expm1(k)
    assert abs(expcurve(0))<1e-10 and abs(expcurve(1)-1)<1e-10
    assert 0<=expcurve(rng.random())<=1
print("All 64 density settings: normalized stereo window sum bounds checked.")
# Independent phasors: duration, read-span/pitch correspondence, and
# amplitude normalization remain correct for arbitrary relative phases.
def voice_duration(base, spread, u):
    lo=max(10,base*(1-spread)); hi=min(2000,base*(1+spread))
    return lo+u*(hi-lo)
for n in range(1,65):
    for spread in (0,0.3,0.95):
        for base in (10,120,2000):
            lengths=[voice_duration(base,spread,rng.random()) for _ in range(n)]
            assert all(10<=d<=2000 for d in lengths)
            if spread==0: assert all(d==base for d in lengths)
            for d in lengths:
                f=1000/d
                pitch_ratio=2**(rng.uniform(-36,36)/12)
                span=d*44100*pitch_ratio/1000
                assert math.isclose(f*span/44100,pitch_ratio,rel_tol=1e-12)
            for t in (0,0.1,0.76,1.5,10):
                sums=[0.,0.]; weights=[0.,0.]
                for i,d in enumerate(lengths):
                    win=hann(i/n+t*1000/d)
                    pan=(math.sqrt(.5),math.sqrt(.5)) if n%2 and i==n-1 else ((1,0) if i%2==0 else (0,1))
                    for c in range(2):
                        w=win*pan[c]
                        sums[c]+=rng.uniform(-1,1)*w; weights[c]+=w
                for c in range(2):
                    assert abs(sums[c]/max(1,weights[c]))<=1+1e-10
assert voice_duration(120,.3,0)==84
assert voice_duration(120,.3,1)==156
main=(root/'windFlow~.pd').read_text()
voice=(root/'windFlow-voice~.pd').read_text()
head=(root/'windFlow-head~.pd').read_text()
assert len(re.findall(r'\bphasor~ ',main))==1 # shared scan only
assert len(re.findall(r'\bphasor~ ',voice))==1 # 64 local instances via clone
assert "clone windFlow-voice~ 64" in main
assert "cos~" in head and "*~ -0.5" in head and "+~ 0.5" in head
print("Independent grain-clock model: all densities, duration limits, pitch/read-span consistency, and asynchronous Hann normalization checked.")
print("20,000 randomized ADSR duration, sustain amplitude, stage endpoints and exponential shape checks passed.")
# Exhaustive verification of the packed hexagram format and fixed line assignment.
for code in range(4096):
    states=[int(code / 4**i)%4 for i in range(6)]
    assert sum(state*4**i for i,state in enumerate(states))==code
    assert all(0<=state<=3 for state in states)
    assert all(states[voice%6]==((code >> (2*(voice%6))) & 3) for voice in range(64))
    for line,state in enumerate(states):
        s1=[0,2,4,6,8,10][line]
        s2=[0,2,3,5,7,9][line]
        def pitch(g):return [s1,s2,s1-1+g,s2-g][state]
        assert pitch(1)-pitch(0)==(0,0,1,-1)[state]
        assert pitch(0)==(s1,s2,s1-1,s2)[state]
        assert pitch(1)==(s1,s2,s1,s2-1)[state]
        assert min(pitch(0),pitch(1))<=pitch(.5)<=max(pitch(0),pitch(1))
assert [sum(voice%6==line for voice in range(64)) for line in range(6)]==[11,11,11,11,10,10]
print("All 4096 hexagrams: six-state encoding, fixed voice mapping and semitone endpoints verified.")
# Verify the event-timer state model: retrigger cancels previous due time,
# audition holds indefinitely, fade to zero sleeps after the guard.
class Activity:
    def __init__(self):
        self.active=False
        self.due=None
        self.sleep=True
    def advance(self,t):
        if self.due is not None and t>=self.due:
            self.active=False;self.due=None
    def strike(self,t,duration):
        self.advance(t);self.active=True;self.due=t+duration+20
    def ramp(self,t,target,duration):
        self.advance(t);self.due=None
        if target>0:self.active=True
        else:self.due=t+duration+20
    def heads(self,density):
        return sum(i<density and (self.active or not self.sleep) for i in range(64))
for n in range(1,65):
    a=Activity();assert a.heads(n)==0
    a.strike(0,1000);assert a.heads(n)==n
    a.strike(800,1000);a.advance(1020);assert a.heads(n)==n
    a.advance(1820);assert a.heads(n)==0
    a.ramp(2000,1,30);a.advance(5000);assert a.heads(n)==n
    a.ramp(5000,0,30);a.advance(5049);assert a.heads(n)==n
    a.advance(5050);assert a.heads(n)==0
    a.sleep=False;assert a.heads(n)==n
print("Activity model: retrigger cancellation, audition, release, bypass and density masks checked.")
with wave.open(str(root/'demo.wav')) as w:
    assert w.getnframes()==264600 and w.getframerate()==44100 and w.getnchannels()==1
print("demo.wav header valid")
# Autonomous drift mathematical model and connectivity checks.
for _ in range(25000):
    u=rng.random()
    a,b=rng.uniform(-1,1),rng.uniform(-1,1)
    gliding=a+(b-a)*u
    assert -1<=gliding<=1
    d0=rng.uniform(10,2000); depth=rng.uniform(0,.95)
    d=min(2000,max(10,d0*(1+depth*gliding)))
    assert 10<=d<=2000
    velocity=min(4,max(-4,rng.uniform(-4,4)+rng.uniform(0,4)*gliding))
    assert -4<=velocity<=4
    density=min(64,max(1,rng.randrange(1,65)+rng.uniform(0,63)*gliding))
    gains=[min(1,max(0,density-i)) for i in range(64)]
    assert math.isclose(sum(gains),density,abs_tol=1e-10)
    assert sum(g>0 for g in gains)==math.ceil(density)
    assert sum(0<g<1 for g in gains)<=1
    i=rng.randrange(64)
    p0=2*((i*.61803398875+.5)%1)-1
    pan=min(1,max(-1,p0+rng.random()*gliding))
    l,r=math.sqrt(.5*(1-pan)),math.sqrt(.5*(1+pan))
    assert math.isclose(l*l+r*r,1)
    # Same panning and fractional-density coefficients normalize signal weights.
    weights=[0.,0.];audio=[0.,0.]
    for i,g in enumerate(gains):
        if g==0:continue
        p=min(1,max(-1,2*((i*.61803398875+.5)%1)-1+rng.uniform(-.5,.5)))
        w=g*hann(rng.random())
        for c,k in enumerate((math.sqrt(.5*(1-p)),math.sqrt(.5*(1+p)))):
            weights[c]+=w*k;audio[c]+=rng.uniform(-1,1)*w*k
    for c in range(2):
        assert abs(audio[c]/max(1,weights[c]))<=1+1e-10
class VoiceSwitch:
    def __init__(self):
        self.active=False;self.due=None
    def target(self,t,g):
        self.advance(t)
        if g>0:
            self.due=None;self.active=True
        elif self.active and self.due is None:
            self.due=t+120
    def advance(self,t):
        if self.due is not None and t>=self.due:
            self.active=False;self.due=None
v=VoiceSwitch()
v.target(0,1);assert v.active
v.target(10,0);v.advance(100);assert v.active
v.target(105,.1);v.advance(200);assert v.active
v.target(300,0);v.advance(419);assert v.active
v.advance(420);assert not v.active
# New route selectors and all four drift instances are present and local/shared
# allocation matches design. Check selector destinations by actual graph.
# Resolve the instance-local cleanup buses in the nested canvases.
canvases=parse_canvases(main.splitlines())
nodes={};connections=[]
for c,(nn,ww) in enumerate(canvases):
    nodes.update({(c,i):l for i,l in enumerate(nn) if isinstance(l,str)})
    for l in ww:
        a,ao,b,bi=map(int,re.findall(r'\d+',l));connections.append(((c,a),ao,(c,b),bi))
receivers={}
for i,l in nodes.items():
    if r' r \$0-clean-' in l:
        key=l.split()[-1];assert key not in receivers
        receivers[key]=i
def effective_dest(a,ao):
    out=[]
    for src,port,b,bi in connections:
        if src!=a or port!=ao:continue
        if b in nodes and r' s \$0-clean-' in nodes[b]:
            rec=receivers[nodes[b].split()[-1]]
            out.extend(effective_dest(rec,0))
        else:out.append((b,bi))
    return out
for name in ('sizedrift','sizedrifttime','scandrift','scandrifttime','densitydrift','densitydrifttime','pandrift','pandrifttime','autonomy'):
    route=next(i for i,l in nodes.items() if ' route ' in l and name in l.rstrip(';').split()[5:])
    idx=nodes[route].rstrip(';').split()[5:].index(name)
    ((clip,_),)=effective_dest(route,idx)
    assert ' clip ' in nodes[clip]
    assert any((r's \$0-'+name+';') in nodes[b] for b,bi in effective_dest(clip,0))
assert main.count(' windFlow-drift;')==2
assert voice.count(' windFlow-drift;')==2
assert 'clip 1 3600000' in main and 'clip 1 3600000' in (root/'windFlow-adsr~.pd').read_text()
print("Autonomous drift model: 25,000 random bounds, fractional voice weights, equal-power pan, normalized mixes, route wiring and delayed switch cancellation checked.")
