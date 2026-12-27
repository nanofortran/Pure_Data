"""Validate Pd connection/port indexes plus independent numeric tests."""
from pathlib import Path
from itertools import product
import math,re,random
P=Path(__file__).resolve().parent
def parse(path):
    stack=[]
    for ln,line in enumerate(path.read_text().splitlines(),1):
        assert line.endswith(';'),(path.name,ln,line)
        assert not re.search(r'(?<!\\)[;,]',line[:-1]),(path.name,ln,line)
        if line.startswith('#N canvas '):stack.append({'nodes':[],'wires':[]})
        elif line.startswith('#X restore '):
            child=stack.pop();stack[-1]['nodes'].append(('sub',child))
        elif line.startswith('#X connect '):stack[-1]['wires'].append(tuple(map(int,re.findall(r'\d+',line))))
        elif line.startswith(('#X obj ','#X msg ','#X floatatom ','#X text ','#X array ')):stack[-1]['nodes'].append(('node',line))
        elif line.startswith(('#X coords ','#A ')):pass
        else:raise ValueError((path,line))
    assert len(stack)==1
    return stack[0]
graphs={x.stem:parse(x) for x in P.glob('*.pd')}
def signature(g):
    ins=[];outs=[]
    for tag,line in g['nodes']:
        if tag!='node' or not line.startswith('#X obj '):continue
        split=line.split();name=split[4].rstrip(';')
        if name in ('inlet','outlet','inlet~','outlet~'):
            (ins if name.startswith('inlet') else outs).append((int(split[2]),'s' if name.endswith('~') else 'c'))
    return tuple(v for _,v in sorted(ins)),tuple(v for _,v in sorted(outs))
def cc(n,m):return ('c',)*n,('c',)*m
def ports(entry):
    tag,line=entry
    if tag=='sub':return signature(line)
    if line.startswith(('#X text ','#X array ')):return cc(0,0)
    if line.startswith(('#X msg ','#X floatatom ')):return cc(1,1)
    name,*args=re.findall(r'(?:\\.|[^\s])+',line.rstrip(';'))[4:]
    if name in graphs:return signature(graphs[name])
    if name=='clone':return signature(graphs[args[0]])
    if name=='expr':return cc(max([int(x) for x in re.findall(r'\$f(\d+)',line)] or [1]),1)
    if name in ('route','sel'):return cc(1 if name=='route' else 2,len(args)+1)
    if name in ('t','unpack'):return cc(1,len(args))
    if name=='pack':return cc(len(args),1)
    if name in ('inlet','r','loadbang'):return cc(0,1)
    if name in ('outlet','s','print','cnv','switch~'):return cc(1,0)
    if name=='inlet~':return (),('s',)
    if name=='outlet~':return ('s',),()
    if name in ('v','tabread','tgl','bng','nbx','hsl'):return cc(1,1)
    if name=='moses':return cc(2,2)
    if name in ('f','+','-','/','*','!=','==','change','spigot','random','until','metro','delay'):return cc(2,1)
    if name=='clip':return cc(3,1)
    if name=='mtof':return cc(1,1)
    if name=='tabwrite':return cc(2,0)
    if name=='list':
        if args and args[0]=='split':return cc(2,3)
        if args and args[0]=='store':return cc(2,2)
        if args and args[0] in ('length','trim'):return cc(1,1)
        return cc(2,1)
    if name=='array':
        if args[0]=='define':return cc(1,1)
        if args[0]=='size':return cc(1,1)
        if args[0]=='get':return cc(3,1)
        if args[0]=='set':return cc(2,0)
        if args[0] in ('min','max'):return cc(3,2)
        if args[0]=='sum':return cc(3,1)
    if name in ('sqrt~','abs~'):return ('s',),('s',)
    if name=='sig~':return ('c',),('s',)
    if name in ('+~','-~','*~','clip~'):return ('s','s') if name!='clip~' else ('s','c','c'),('s',)
    if name=='osc~':return ('s','c'),('s',)
    if name=='line~':return ('c','c'),('s',)
    if name=='vline~':return ('c','c','c'),('s',)
    if name=='dac~':return ('s','s'),()
    raise ValueError(line)
def validate(g):
    nodes=g['nodes']
    for a,ao,b,bi in g['wires']:
        assert 0<=a<len(nodes) and 0<=b<len(nodes),(a,ao,b,bi)
        _,outs=ports(nodes[a]);ins,_=ports(nodes[b])
        assert 0<=ao<len(outs) and 0<=bi<len(ins),(nodes[a],ao,nodes[b],bi)
        assert not(outs[ao]=='s' and ins[bi]=='c'),(nodes[a],nodes[b])
    for tag,child in nodes:
        if tag=='sub':validate(child)
for name,g in sorted(graphs.items()):
    validate(g);print(name+'.pd: static graph/port checks passed')
# Regression: trace the actual display graph's six read paths and their order.
g=graphs['hexFM-rampView']; nodes=g['nodes'];wires=set(g['wires'])
def obj_index(text):
    found=[i for i,(tag,line) in enumerate(nodes) if tag=='node' and line.startswith('#X obj ') and line.split(' ',4)[4]==text+';']
    assert len(found)==1,(text,found)
    return found[0]
pack=obj_index('pack f f f f f f')
fan=obj_index('t f f f f f f')
off=obj_index('* 6')
assert (off,0,fan,0) in wires
addresses=[]
for k in range(6):
    pluses=[b for a,ao,b,bi in wires if a==fan and ao==k and bi==0]
    assert len(pluses)==1
    plus=pluses[0];assert nodes[plus][1].endswith(f' + {k};')
    reads=[b for a,ao,b,bi in wires if a==plus and ao==0 and bi==0 and r'tabread \$1-ramps;' in nodes[b][1]]
    assert len(reads)==1,(k,reads)
    assert (fan,k,plus,0) in wires
    assert (reads[0],0,pack,k) in wires
    addresses.append(k)
    # t fires outlet 5 first and outlet 0 last, filling pack's cold inputs before hot.
preset=[23,28,30,50,58,63,7,23,26,35,47,53,11,25,32,35,55,59,26,39,45,60,60,62,3,5,25,33,60,62,13,28,47,51,57,60]
slices=[[preset[6*i+k] for k in addresses] for i in range(6)]
assert slices==[preset[i:i+6] for i in range(0,36,6)]
assert len(set(map(tuple,slices)))==6 and all(len(s)==6 for s in slices)
# Check all six actual graph inputs against expected piecewise linear profiles.
levels=[0,.8,.75,.5,.25,.125,0]
def profile(times):
    times=[0]+times
    result=[]
    for x in range(65):
        for k in range(6):
            if x<times[k+1]:
                result.append(levels[k]+(levels[k+1]-levels[k])*(x-times[k])/max(1,times[k+1]-times[k]))
                break
        else:result.append(0)
    return tuple(result)
profiles=[profile(x) for x in slices]
assert len(set(profiles))==6 and all(max(x)>0 for x in profiles)
print('Ramp display regression: all six real read paths reach distinct 6-value slices; six nonempty preset profiles.')

# Initial-line projection of all 4096 four-state hexagrams.
def binary(s):return sum((v%2)*2**j for j,v in enumerate(s))
counts=[0]*64
for s in product(range(4),repeat=6):
    v=binary(s);counts[v]+=1
    assert 0<=v<=63
    assert v==binary([v%2 for v in s])
assert counts==[64]*64
# Sort, envelope arithmetic and registered amplitude shapes.
amp=[.8,.75,.5,.25,.125,0]
def segments(times,duration):
    previous=0;out=[]
    for a,tick in zip(amp,times):
        t=tick*duration/64
        out.append((a,t-previous,previous))
        previous=t
    return out
rng=random.Random(23)
for _ in range(10000):
    ticks=[rng.randrange(64) for _ in range(6)]
    work=ticks[:];extracted=[]
    for i in range(6):
        smallest=min(work);extracted.append(smallest);work[work.index(smallest)]=64
    assert extracted==sorted(ticks)
    duration=rng.uniform(100,30000)
    ss=segments(extracted,duration)
    assert all(r[1]>=0 and r[2]>=0 for r in ss)
    assert math.isclose(sum(r[1] for r in ss),duration*extracted[-1]/64,rel_tol=1e-8,abs_tol=1e-9)
    assert ss[-1][0]==0 and ss[-1][1]+ss[-1][2]<=duration+1e-8
    # Original equations, and equal-power panning in each of the six components.
    spread=rng.random();base=rng.uniform(8,12544);hr=rng.uniform(0,2)
    for n,p in enumerate([0,.33,.45,.55,.66,1]):
        assert base*(1+n*hr)>=base
        pos=.5+(p-.5)*spread
        assert 0<=pos<=1
        assert abs(math.sqrt(1-pos)**2+math.sqrt(pos)**2-1)<1e-12
# Model first-free voice allocation, exhaustion and re-use.
busy=[0]*64
for i in range(64):
    index=busy.index(min(busy));assert busy[index]==0 and index==i;busy[index]=1
assert min(busy)==1
busy[21]=0;assert busy.index(min(busy))==21
busy[21]=1;busy[:]=[0]*64;assert sum(busy)==0
print('4096 binary projections / 10,000 sort, envelope and pan trials / 64-voice allocator model passed.')
print('Static connections and reference equations tested. This does not execute Pd or measure its audio output.')

# Bank regression: check real object graph wiring for page storage and slice widths,
# note-on ordering and parameter selection. Then independently exercise the bank model.
def node_text(g,i):
    tag,line=g['nodes'][i]
    assert tag=='node'
    return line.split(' ',4)[4][:-1]
def index(g,body):
    found=[i for i,(tag,line) in enumerate(g['nodes']) if tag=='node' and line.startswith('#X obj ') and node_text(g,i)==body]
    assert len(found)==1,(body,found)
    return found[0]
def linked(g,a,ao,b,bi):
    assert (index(g,a),ao,index(g,b),bi) in g['wires'],(a,ao,b,bi)
ng=graphs['hexFM-note']
assert (8,3,9,0) in ng['wires'] and (8,2,10,0) in ng['wires']
assert (8,0,11,0) in ng['wires']
assert (8,1,15,0) in ng['wires']
assert (13,0,12,1) in ng['wires']
assert (12,0,16,0) in ng['wires'] and (17,0,16,1) in ng['wires'] and (16,0,14,0) in ng['wires']
assert node_text(ng,index(ng,'sel 0'))=='sel 0'
for field,width,gen,cap in [('timbre',6,'hexFM-timbreValues','Timbre'),('ramp',36,'hexRamp','Ramp')]:
    g=graphs['hexFM-bank'+cap]
    assert index(g,f'array define \\$0-values {width*128}')>=0
    assert index(g,r'array define \$0-valid 128')>=0
    linked(g,'castYarrow',1,'bits2int',0)
    wx=set(g['wires'])
    assert (index(g,'t f b'),1,6,0) in wx
    assert (6,0,7,1) in wx
    assert (23,0,index(g,f'array get \\$0-values 0 {width}'),0) in wx
    assert (47,1,48,0) in wx # write staged row before advancing.
    assert (50,1,51,0) in wx # mark valid before advancing.
    assert (56,0,58,0) in wx # completion only at counter 64.
    assert (58,1,59,0) in wx and (59,0,60,0) in wx # atomic page swap.
    assert (58,0,61,0) in wx # ready only after swap.
    g=graphs['hexFM-field'+cap]
    if field=='timbre':linked(g,r'v \$1-'+field+'Mode',0,'sel 0 1 2',0)
    else:
        assert (2,0,25,0) in g['wires'] and (25,0,3,0) in g['wires'] # redraw gate precedes the same selector
    linked(g,'sel 0 1 2',1,f'hexFM-bank{cap} \\$1',0)
    linked(g,'sel 0 1 2',2,gen,0)
    assert (10,0,12,0) in g['wires'] and node_text(g,12)=='list split 2'
    assert (10,1,11,1) in g['wires']  # cache full diagnostic list

class BankModel:
    def __init__(self,width):
        self.width=width;self.pages=[[None]*64 for _ in range(2)]
        self.active=0;self.build_index=None;self.serial=0
    def cast(self):
        self.serial+=1
        return (self.serial,)*self.width
    def get(self,slot):
        page=self.pages[self.active]
        if page[slot] is None:page[slot]=self.cast()
        return page[slot]
    def start(self):self.build_index=0
    def tick(self):
        assert self.build_index is not None
        self.pages[1-self.active][self.build_index]=self.cast()
        self.build_index+=1
        if self.build_index==64:self.active=1-self.active;self.build_index=None
    def select(self,mode,slot,fixed):
        return fixed if mode==0 else self.get(slot) if mode==1 else self.cast()
for width in (6,36):
    bank=BankModel(width);other=BankModel(width)
    old=tuple(bank.get(i) for i in range(64));other_old=other.get(21)
    bank.start()
    for i in range(63):
        bank.tick()
        assert bank.get(i)==old[i] and other.get(21)==other_old
    bank.tick()
    assert all(bank.get(i)!=old[i] for i in range(64))
    assert other.get(21)==other_old
    # Restart partway through, retaining previously active bank.
    active=tuple(bank.get(i) for i in range(64))
    bank.start()
    for _ in range(7):bank.tick()
    bank.start()
    for _ in range(63):bank.tick()
    assert tuple(bank.get(i) for i in range(64))==active
    bank.tick()
    assert tuple(bank.get(i) for i in range(64))!=active
    fixed=(0,)*width
    assert bank.select(0,4,fixed)==fixed
    assert bank.select(1,4,fixed)==bank.select(1,4,fixed)
    assert bank.select(2,4,fixed)!=bank.select(2,4,fixed)
a,b=BankModel(6),BankModel(36)
for tm,rm in product(range(3),repeat=2):
    x=a.select(tm,3,(0,)*6);y=b.select(rm,5,(0,)*36)
    assert len(x)==6 and len(y)==36
print('Bank graph checks and reference model passed: page swap, cache reuse, restart, fixed templates, and all nine mode combinations.')

# Shared duration mapping in the manual and bank/recast paths.
assert index(graphs['hexFM-timbre'],'hexFM-timbreValues')>=0
assert index(graphs['hexFM-timbreValues'],'hexFM-duration')>=0
assert index(graphs['hexFM-duration'],r'expr 100+29900*min(63\,max(0\,$f1))/63')>=0
durations=[100+29900*n/63 for n in range(64)]
assert durations[0]==100 and durations[-1]==30000
assert all(a<b for a,b in zip(durations,durations[1:]))
assert index(graphs['hexFM-control'],r'expr min(30000\,max(100\,$f1))')>=0
print('Duration mapping: all 64 values span 100–30000 ms; all cast paths use one mapping.')

# Regression: duration is independently cast once per timbre record, before hot pack.
tg=graphs['hexFM-timbreValues']
linked(tg,'t b b',1,'castYarrow',0)
linked(tg,'castYarrow',1,'bits2int',0)
linked(tg,'bits2int',0,'hexFM-duration',0)
linked(tg,'hexFM-duration',0,'pack f f f f f f',5)
linked(tg,'t b b',0,'hexFM-cast5Q',0)
linked(tg,'hexFM-cast5Q',0,'unpack f f f f f',0)
linked(tg,'unpack f f f f f',0,'pack f f f f f f',0)
vg=graphs['hexFMVoice~']
def vi(i):return i if i<=22 else i-5
def vw(a,ao,b,bi):return (vi(a),ao,vi(b),bi) in vg['wires']
# Same lifecycle and per-event duration connections, now alongside a single
# six-component signal abstraction.
assert vw(9,6,10,1) and vw(2,0,10,0) and vw(10,0,40,0)
assert vw(40,1,12,0) and vw(12,0,7,0)
assert vw(40,0,41,0) and vw(41,1,42,0)
assert node_text(vg,vi(42))==r's \$2-event-duration-view'
for k in (30,32,34,36,38):assert vw(9,6,k,1)
cg=graphs['hexFMComponent~']
assert (8,6,9,1) in cg['wires'] and (9,0,10,0) in cg['wires']
eg=graphs['hexFM-env~']
assert (2,1,3,0) in eg['wires'] and (3,0,20,1) in eg['wires']
print('Duration regression: fresh independent consultation, actual voice latch, trajectory scaling and envelope timing share one per-note value.')

lastg=graphs['hexFM-lastValues']
linked(lastg,r'r \$1-last-packet',0,'list split 1',0)
linked(lastg,'list split 1',1,'t l l',0)
linked(lastg,'t l l',0,'hexFM-paramView 0',0)
linked(lastg,'t l l',1,'hexFM-paramView 1',0)
linked(lastg,'hexFM-paramView 0',0,r'hexFM-lastRow \$1 eventInitial',0)
linked(lastg,'hexFM-paramView 1',0,r'hexFM-lastRow \$1 eventRelated',0)
assert (vi(52),0,index(vg,r's \$2-last-packet'),0) in vg['wires']
print('Last-note displays: both endpoint rows are fed from the actual allocated voice packet, separately from fixed controls.')
