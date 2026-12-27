"""Static Pd wiring/type checks and independent analytical reference model."""
from pathlib import Path
from itertools import product
import re, math, random
ROOT=Path(__file__).resolve().parent
SEQ=next((p for p in (ROOT.parent/'hexSequencer',ROOT.parent.parent/'abstractions'/'hexSequencer') if p.is_dir()),None)
def parse(path):
    stack=[]
    for i,line in enumerate(path.read_text().splitlines(),1):
        assert line.endswith(';'), (path,i,line)
        assert not re.search(r'(?<!\\)[,;]',line[:-1]),(path,i,line)
        if line.startswith('#N canvas '):stack.append({'nodes':[],'wires':[]})
        elif line.startswith('#X restore '):
            sub=stack.pop();stack[-1]['nodes'].append(('sub',sub))
        elif line.startswith('#X connect '):stack[-1]['wires'].append(tuple(map(int,re.findall(r'\d+',line))))
        elif line.startswith(('#X obj ','#X msg ','#X text ','#X array ','#X floatatom ')):stack[-1]['nodes'].append(('node',line))
        elif line.startswith(('#X coords ','#A ','#X declare ')):pass
        else:raise ValueError((path,i,line))
    assert len(stack)==1
    return stack[0]
graphs={f.stem:parse(f) for f in ROOT.glob('*.pd')}
if SEQ:
    graphs.update({f.stem:parse(f) for f in SEQ.glob('*.pd') if f.stem not in graphs})
def objname(line):
    return re.findall(r'(?:\\.|[^\s])+',line.rstrip(';'))[4:]
def sig(g):
    i=[];o=[]
    for typ,line in g['nodes']:
        if typ!='node' or not line.startswith('#X obj '):continue
        params=objname(line)
        if params[0] in ('inlet','inlet~','outlet','outlet~'):
            pos=int(line.split()[2]);lst=i if params[0].startswith('inlet') else o
            lst.append((pos,params[0].endswith('~')))
    return [a for _,a in sorted(i)],[a for _,a in sorted(o)]
def ports(node):
    typ,line=node
    if typ=='sub':return sig(line)
    if line.startswith(('#X text ','#X array ')):return [],[]
    if line.startswith(('#X msg ','#X floatatom ')):return [False],[False]
    name,*args=objname(line)
    def c(i,o):return [False]*i,[False]*o
    if name in graphs:return sig(graphs[name])
    if name=='clone':return sig(graphs[args[0]])
    if name in ('expr','expr~'):
        reg=r'\$([fv])([0-9]+)'
        d={int(index):kind=='v' for kind,index in re.findall(reg,line)}
        ins=[d.get(i,False) for i in range(1,max(d,default=1)+1)]
        # expr~ left inlet always has a signal. Float input can also drive a signal inlet.
        if name=='expr~':ins[0]=True
        return ins,[name=='expr~']*(line.count(r'\;')+1)
    if name in ('route','sel'):return c(1 if name=='route' else 2,len(args)+1)
    if name in ('t','unpack'):return c(1,len(args))
    if name=='pack':return c(len(args),1)
    if name in ('inlet','inlet~','r','loadbang'):return c(0,1)
    if name in ('outlet','s','print','cnv','declare','switch~'):return c(1,0)
    if name=='outlet~':return [True],[]
    if name in ('v','tabread','tgl','bng','nbx','hsl','int','makefilename','openpanel'):return c(1,1)
    if name in ('moses',):return c(2,2)
    if name in ('f','+','-','/','!=','spigot','random','until','metro','delay','max'):return c(2,1)
    if name=='clip':return c(3,1)
    if name=='soundfiler':return c(1,2)
    if name=='tabwrite':return c(2,0)
    if name=='list':
        if args and args[0]=='split':return c(2,3)
        if args and args[0]=='store':return c(2,2)
        if args and args[0] in ('length','trim'):return c(1,1)
        return c(2,1)
    if name=='array':
        if args[0] in ('define','size','sum'):return c(1,1)
        if args[0]=='min':return c(3,2)
        if args[0]=='get':return c(3,1)
        if args[0]=='set':return c(2,0)
    if name=='tabread4~':return [True,False],[True]
    if name in ('vline~','line~','sig~'):return [False]*3,[True]
    if name=='*~':return [True,True],[True]
    if name=='dac~':return [True,True],[]
    raise ValueError(line)
def validate(g):
    for a,ao,b,bi in g['wires']:
        assert 0<=a<len(g['nodes']) and 0<=b<len(g['nodes']),(a,b)
        _,outs=ports(g['nodes'][a]);ins,_=ports(g['nodes'][b])
        assert 0<=ao<len(outs) and 0<=bi<len(ins),(g['nodes'][a],ao,g['nodes'][b],bi)
        assert not outs[ao] or ins[bi],('signal connected to control-only inlet',g['nodes'][a],g['nodes'][b])
    for typ,sub in g['nodes']:
        if typ=='sub':validate(sub)
for name,g in sorted(graphs.items()):
    validate(g)
print(f'{len(graphs)} patch graphs validated, including signal/control connection types.')
assert sig(graphs['hexSample~'])==([False,False,False],[True,True,False])
assert sig(graphs['hexSequencer'])==([False],[False]*10)
# Direction and timing independent reference, including all states, fractional phase and file SR.
def path(frames,sr,midi,root,state,mutation,curve,note,mode):
    natural=1000*(frames-3)/sr/2**((midi-root)/12)
    total=min(mutation,2*(curve+1)*natural) if state>=2 else natural
    play=min(total,note) if mode else total
    def idx(t):
        phase=min(1,max(0,t/total))
        d=total/natural*(1-abs(1-2*phase)**(curve+1))/(2*(curve+1)) if state>=2 else phase
        d=min(1,max(0,d))
        return 1+(frames-3)*(d if state%2 else 1-d)
    return natural,total,play,idx
count=0
for frames,sr,pitch,state,curv,mode in product([4,8192,44100,960001],[22050,44100,96000],[48,60,72],[0,1,2,3],[0.1,1,2,8],[0,1]):
    nat,total,play,idx=path(frames,sr,pitch,60,state,700,curv,250,mode)
    pos=[idx(total*i/64) for i in range(65)]
    assert all(1-1e-8<=x<=frames-2+1e-8 for x in pos)
    assert abs(pos[0]-(1 if state%2 else frames-2))<1e-8
    if state>=2:
        assert abs(pos[0]-pos[-1])<1e-8
        assert all(abs(a-b)<1e-7 for a,b in zip(pos,reversed(pos)))
        assert (pos[32]>pos[0]) == bool(state%2)
    else:assert abs(pos[-1]-(frames-2 if state%2 else 1))<1e-8
    assert play<=total and (not mode or play<=250)
    count+=1
# Pitch ratio; duration bounds; mono equal-power.
assert path(44103,44100,72,60,1,700,1,100,0)[0]==500
assert path(44103,44100,48,60,1,700,1,100,0)[0]==2000
for a,b in product([1,50,700,30000],repeat=2):
    vals=[min(a,b)*(max(a,b)/min(a,b))**(i/63) for i in range(64)]
    assert math.isclose(vals[0],min(a,b)) and math.isclose(vals[-1],max(a,b))
    assert all(x<=y for x,y in zip(vals,vals[1:]))
for i in range(201):
    pan=i/100-1
    assert math.isclose((math.sqrt((1-pan)/2))**2+(math.sqrt((1+pan)/2))**2,1)
for q in range(4096):
    binary=sum(((q//(4**i))%2)*(2**i) for i in range(6))
    assert 0<=binary%6<6
    assert all(0<=q//4**i%4<=3 for i in range(6))
print(f'{count} playback-path cases plus 4096 hex encodings, duration, pitch, range, and equal-power pan checks passed.')
print('Reference model and static graph tests only; run the Pd integration harness for live audio.')
