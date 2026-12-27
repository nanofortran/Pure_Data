"""Independent model and a small control-flow simulation of hexFM-trajectory.pd.

Not Pure Data: simulates just the control objects used by the scheduling
patch. This checks actual connection order, cold inlets, arrays and loops,
as well as the mathematical trajectory model. Use test_trajectory_runtime.py
to execute the original patches in Pd itself.
"""
from pathlib import Path
import math,random,re
ROOT=Path(__file__).resolve().parent
def states(q): return [(q//4**i)%4 for i in range(6)]
def binary(q,resolved=False):
    return sum(2**i*((v%2)^(int(resolved)*(v//2))) for i,v in enumerate(states(q)))
def clamp(x,lo,hi): return min(hi,max(lo,x))
def value(q,t,settings,scale=1):
    if q<0:return -q-1
    ans=0
    for i,((start,duration,curve),state) in enumerate(zip(settings,states(q))):
        u=clamp((t-start)/max(1e-6,min(duration,1-start)),0,1)**curve
        ans+=2**i*(state if state<2 else u if state==2 else 1-u)
    return ans*scale
def points(q,settings):
    if q<0:return [0.]
    ts={0.}
    for state,(s,d,c) in zip(states(q),settings):
        if state>=2:
            ts.update(s+min(d,1-s)*k/16 for k in range(17))
    return sorted(ts)
def verify_segments(segments,q,duration,settings,scale=1):
    assert segments and len(segments)<=103
    prev=0.
    ends=[]
    for val,dt,delay in segments:
        assert dt>=-0.01 and delay>=-0.01
        assert math.isclose(delay,prev,abs_tol=.05,rel_tol=1e-5),(delay,prev)
        end=delay+dt;ends.append(end)
        assert end<=duration+.05
        expected=value(q,clamp(end/duration,0,1),settings,scale)
        # Pd console floats have limited precision, including near steep curved endpoints.
        assert math.isclose(val,expected,abs_tol=.03,rel_tol=5e-4),(q,end,val,expected)
        prev=end
    expected=points(q,settings)
    for t in expected:assert any(math.isclose(t*duration,end,abs_tol=.05,rel_tol=1e-5) for end in ends),(q,t,ends)
    assert math.isclose(segments[0][0],value(q,0,settings,scale),abs_tol=.001)
    assert math.isclose(segments[-1][0],value(q,1,settings,scale),abs_tol=.001)
def compile_expr(expr):
    s=expr.replace(r'\,',',')
    s=re.sub(r'\bif\(', 'iff(',s)
    s=re.sub(r'\$f(\d+)',lambda m:f'a[{int(m[1])-1}]',s)
    s=s.replace('&&',' and ').replace('||',' or ')
    return compile(s,'<pd expr>','eval')
def eval_expr(expr,args):
    return eval(expr,{'__builtins__':{}},{'a':args,'iff':lambda b,x,y:x if b else y,'int':int,'min':min,'max':max,'pow':pow})
def expr_source(name):
    return next(l.split(' expr ',1)[1][:-1] for l in (ROOT/name).read_text().splitlines() if l.startswith('#X obj ') and ' expr ' in l)
QS=compile_expr(expr_source('hexFM-qScalar.pd'))
QP=compile_expr(expr_source('hexFM-qPart.pd'))

class ScheduleGraph:
    """Execute actual scheduling graph with known parent timing arrays."""
    def __init__(self,field,scale,settings):
        self.nodes=[]; self.wires={};self.v={};self.recv={};self.arrays={};self.out=[];self.local={};self.stop={}
        self.arrays.update({'parent-mutation-'+k:[v[i] for fielddata in settings for v in fielddata] for i,k in enumerate(('start','duration','curve'))})
        for l in (ROOT/'hexFM-trajectory.pd').read_text().splitlines():
            if l.startswith('#X connect '):
                a,ao,b,bi=map(int,re.findall(r'\d+',l));self.wires.setdefault((a,ao),[]).append((b,bi));continue
            if l.startswith(('#X obj ','#X msg ','#X text ')):
                kind=l.split()[1];s=l.split(' ',4)[4][:-1]
                for x,y in ((r'\$0','local'),(r'\$1','parent'),(r'\$2',str(field)),(r'\$3',str(scale))):s=s.replace(x,y)
                name,args=(kind,s) if kind!='obj' else (s.split()[0],s.partition(' ')[2])
                i=len(self.nodes);self.nodes.append((name,args))
                local=self.local[i]={}
                if name=='expr':local['code']=compile_expr(args);local['args']=[0.]*max(map(int,re.findall(r'\$f(\d+)',args)))
                if name in ('f','*','+','-','change'):local['val']=float(args or 0)
                if name=='pack':local['args']=[0. if k=='f' else float(k) for k in args.split()]
                if name=='array' and args.startswith('define '):
                    _,key,size=args.split();self.arrays[key]=[0.]*int(size)
                if name=='tabwrite':local['idx']=0
                if name=='r':self.recv.setdefault(args,[]).append(i)
                if name=='hexFM-qPart':local['args']=[0.]*5
                if name=='until':self.stop[i]=False
    def send(self,i,o,val=None):
        for k,p in self.wires.get((i,o),[]):self.receive(k,p,val)
    def receive(self,i,port,val):
        name,args=self.nodes[i];d=self.local[i]
        if name=='inlet':self.send(i,0,val)
        elif name=='outlet':self.out.append(val)
        elif name=='msg':
            parts=args.split();self.send(i,0,tuple(parts) if parts[0]=='set' else 'stop' if parts[0]=='stop' else float(parts[0]))
        elif name=='t':
            for j,k in reversed(list(enumerate(args.split()))):
                self.send(i,j,None if k=='b' else val)
        elif name=='unpack':
            for j,v in reversed(list(enumerate(val))):self.send(i,j,v)
        elif name=='expr':
            d['args'][port]=val
            if port==0:self.send(i,0,eval_expr(d['code'],d['args']))
        elif name=='moses':
            if val<float(args):self.send(i,0,val)
            else:self.send(i,1,val)
        elif name=='sel':
            sels=[float(x) for x in args.split()]
            self.send(i,sels.index(val) if val in sels else len(sels),None if val in sels else val)
        elif name=='v':
            if val is None:self.send(i,0,self.v.get(args,0.))
            else:self.v[args]=val
        elif name=='f':
            if val is not None:d['val']=val
            if port==0:self.send(i,0,d['val'])
        elif name in ('*','+','-'):
            if port==1:d['val']=val
            else:self.send(i,0,{'*':lambda:val*d['val'],'+':lambda:val+d['val'],'-':lambda:val-d['val']}[name]())
        elif name=='pack':
            d['args'][port]=val
            if port==0:self.send(i,0,d['args'][:])
        elif name=='array':
            a,key,*opts=args.split()
            if a=='get':
                beg=int(val if val is not None else opts[0] if opts else 0)
                count=int(opts[1]) if len(opts)>1 else len(self.arrays[key])
                self.send(i,0,self.arrays[key][beg:beg+count])
            elif a=='min':
                seq=self.arrays[key];j=min(range(len(seq)),key=seq.__getitem__)
                self.send(i,1,j);self.send(i,0,seq[j])
            else:raise RuntimeError((name,args))
        elif name=='tabread':self.send(i,0,self.arrays[args][int(val)])
        elif name=='tabwrite':
            if port==1:d['idx']=int(val)
            else:self.arrays[args][d['idx']]=val
        elif name=='until':
            if port==1:self.stop[i]=True
            else:
                self.stop[i]=False
                for _ in range(int(val)):
                    if self.stop[i]:break
                    self.send(i,0,None)
        elif name=='s':
            for j in self.recv.get(args,[]):self.send(j,0,val)
        elif name=='change':
            if isinstance(val,tuple):d['val']=float(val[1])
            elif d['val']!=val:d['val']=val;self.send(i,0,val)
        elif name=='hexFM-qPart':
            d['args'][port]=val
            if port==0:self.send(i,0,float(args)*eval_expr(QP,d['args']))
        elif name=='hexFM-qScalar':
            scl,target=map(float,args.split());self.send(i,0,eval_expr(QS,[val,scl,target]))
        else:raise RuntimeError((i,name,args,val))
    def schedule(self,q,duration):
        self.out=[];self.receive(1,0,[q,duration])
        assert self.out.pop(0)=='stop'
        return self.out

def main():
    for q in range(4096):
        assert eval_expr(QS,[q,1,0])==binary(q)
        assert eval_expr(QS,[q,1,1])==binary(q,True)
    rng=random.Random(91)
    for i in range(100):
        config=[[(rng.uniform(0,.999),rng.uniform(.001,1),rng.uniform(.1,8)) for _ in range(6)] for _ in range(8)]
        field=i%8;scale=[.01,2,.01,2,.01,1/63,1/63,1/63][field]
        graph=ScheduleGraph(field,scale,config)
        for q in (rng.randrange(4096),rng.randrange(4096),-3.5,0,1365,4095,2730):
            duration=rng.uniform(100,30000)
            seg=graph.schedule(q,duration)
            verify_segments(seg,q,duration,config[field],scale)
    # Explicit yin-rise then yang-fall; peak exceeds both endpoint values.
    config=[[(0,.6,1)]*6 for _ in range(8)];config[0][2]=(0,.5,2);config[0][4]=(.5,.5,.5)
    graph=ScheduleGraph(0,1,config);s=graph.schedule(865,30000)
    assert max(x[0] for x in s)==29
    print('Quaternary: all 4096 endpoint projections and 701 actual-wiring schedule simulations passed.')
    print('Independent math and limited control-flow simulation only; not a Pd runtime or DSP test.')
if __name__=='__main__':main()
