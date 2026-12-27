"""Real-Pd integration check for the two independent three-mode banks.

Run with python3 test_banks_runtime.py --pd /path/to/pd.
Starts a disposable headless process; waits for actual bank-ready messages.
"""
from pathlib import Path
import argparse,re,shutil,subprocess,tempfile,sys,math
from check_trajectories import binary
ROOT=Path(__file__).resolve().parent
FIXED=(.21,106,.01,18,.11,4600)
RAMPS=(23,28,30,50,58,63,7,23,26,35,47,53,11,25,32,35,55,59,26,39,45,60,60,62,3,5,25,33,60,62,13,28,47,51,57,60)
S='timbreSeed 51'
R='rampSeed 73'
def note(*commands):
    return ['panic',*commands,'60','dumpSelection']
def make_patch(path):
    nodes=[];edges=[]
    def o(s):
        i=len(nodes);nodes.append(f'#X obj {20+(i%7)*200} {20+(i//7)*45} {s};');return i
    def m(s):
        i=len(nodes);nodes.append(f'#X msg {20+(i%7)*200} {20+(i//7)*45} {s};');return i
    def c(a,b,ao=0,bi=0):edges.append(f'#X connect {a} {ao} {b} {bi};')
    fm=o('hexFM-ui~'); status=o('print BANK_STATUS'); marker=o('print TEST')
    c(fm,status,2)
    ready=o('route timbreBankReady rampBankReady');c(fm,ready,2)
    start=o('loadbang');wait=o('delay 30');c(start,wait)
    def phase(trigger,cases,final_commands=None,done=None):
        fan=o('t '+' '.join('b' for _ in range(len(cases)+1)));c(trigger,fan)
        for i,(name,commands) in enumerate(cases):
            t=o('t b b');c(fan,t,len(cases)-i)
            label=m('symbol '+name);c(t,label,1);c(label,marker)
            command=m(r' \, '.join(commands));c(t,command);c(command,fm)
        if final_commands:
            command=m(r' \, '.join(final_commands));c(fan,command);c(command,fm)
        if done is not None:c(fan,done)
    phase(wait,[
        ('fixed1',note('preset')),
        ('fixed2',note()),
        ('bank1',note('timbreMode 1','rampMode 1',S,R)),
        ('bank2',note(S,R)),
        ('recast1',note('timbreMode 2','rampMode 2',S,R)),
        ('recast2',note()),
        ('recastrepeat',note(S,R)),
        ('mixedA',note('timbreMode 0','rampMode 2',R)),
        ('mixedB',note('timbreMode 2','rampMode 0',S)),
        ('fixedreturn',note('timbreMode 0','rampMode 0')),
        ('oldbank',note('timbreMode 1','rampMode 1',S,R)),
        ('duringtimbre',note('castTimbreBank',S,R)),
    ])
    d=o('delay 0');c(ready,d,0)
    phase(d,[
        ('aftertimbre',note(S,R)),
        ('duringramp',note('castRampBank',S,R)),
    ])
    d2=o('delay 0');c(ready,d2,1)
    quitdelay=o('delay 50');quitmsg=m(r'\; pd quit');c(quitdelay,quitmsg)
    phase(d2,[('afterramp',note(S,R))],done=quitdelay)
    # Safety timer avoids hanging if a ready message is missing.
    timeout=o('delay 15000');c(start,timeout);c(timeout,quitmsg)
    path.write_text('\n'.join(['#N canvas 50 50 1500 1260 12;',*nodes,*edges])+'\n')
def verify(log):
    errors=[l for l in log.splitlines() if re.search(r'(^error:|couldn.t create|connection failed|no such object|no method for|inlet: expected)',l,re.I)]
    assert not errors,errors
    result={}; current=None
    for l in log.splitlines():
        if l.startswith('TEST: '):
            current=l.split()[-1];result[current]={}
        if current:
            for tag in ('timbreHex','timbreResolved'):
                if l.startswith('BANK_STATUS: '+tag+' '):
                    result[current][tag]=tuple(map(float,l.split()[2:]))
            for field in ('timbre','ramp'):
                if l.startswith('BANK_STATUS: '+field+'Selection '):
                    vals=tuple(map(float,l.split()[2:]))
                    assert len(vals)==(8 if field=='timbre' else 38),l
                    mode,slot=vals[:2]
                    assert mode in (0,1,2)
                    assert (0<=slot<64 and slot==int(slot)) if mode==1 else slot==-1
                    data=vals[2:]
                    if field=='timbre':
                        assert all(0<=data[i]<=2 for i in (0,2,4)) and 0<=data[1]<=2000 and 0<=data[3]<=2000 and 100<=data[5]<=30000
                    else:
                        assert all(0<=v<=63 and v==int(v) for v in data)
                        for n in range(0,36,6):assert tuple(sorted(data[n:n+6]))==data[n:n+6]
                    result[current][field]=vals
    for group,record in result.items():
        raw=record['timbreHex'];initial=record['timbre'];resolved=record['timbreResolved']
        assert len(raw)==len(initial)==len(resolved)==8
        assert raw[:2]==initial[:2]==resolved[:2] and raw[-1]==initial[-1]==resolved[-1]
        for i,scale in enumerate((.01,2,.01,2,.01),2):
            q=raw[i]
            if q<0:a=b=-q-1
            else:
                assert 0<=q<=4095 and q==int(q)
                a=scale*binary(int(q));b=scale*binary(int(q),True)
            assert math.isclose(a,initial[i],abs_tol=1e-5,rel_tol=1e-5)
            assert math.isclose(b,resolved[i],abs_tol=1e-5,rel_tol=1e-5)
    def get(group,field):return result[group][field]
    def same(a,b,field):return get(a,field)==get(b,field)
    for stage in ('fixed1','fixed2','fixedreturn'):
        for f,preset in [('timbre',FIXED),('ramp',RAMPS)]:
            vals=get(stage,f)
            assert vals[:2]==(0,-1)
            assert all(math.isclose(a,b,rel_tol=1e-5,abs_tol=1e-5) for a,b in zip(vals[2:],preset)),vals
    for f in ('timbre','ramp'):
        assert get('bank1',f)[0]==1
        assert same('bank1','bank2',f),('cached slot hit',f)
        assert same('bank1','oldbank',f),('bank survives mode changes',f)
        assert same('oldbank','duringtimbre',f),('staging does not replace active bank early',f)
        assert get('recast1',f)[0]==2 and same('recast1','recastrepeat',f),('seed reproduction',f)
        assert not same('recast1','recast2',f),('fresh recast',f)
    assert get('mixedA','timbre')[0]==0 and get('mixedA','ramp')[0]==2
    assert get('mixedB','timbre')[0]==2 and get('mixedB','ramp')[0]==0
    assert same('oldbank','aftertimbre','ramp')
    assert get('oldbank','timbre')[:2]==get('aftertimbre','timbre')[:2]
    assert not same('oldbank','aftertimbre','timbre')
    assert same('aftertimbre','duringramp','ramp')
    assert same('aftertimbre','afterramp','timbre')
    assert get('aftertimbre','ramp')[:2]==get('afterramp','ramp')[:2]
    assert not same('aftertimbre','afterramp','ramp')
    assert log.count('BANK_STATUS: timbreBankReady')==1
    assert log.count('BANK_STATUS: rampBankReady')==1
    print('PASS: fixed templates, bank hits, seed reproduction, per-note recasts, mixed modes, and independent staged rebuilds.')
def main():
    ap=argparse.ArgumentParser();ap.add_argument('--pd',default=shutil.which('pd') or shutil.which('puredata'));args=ap.parse_args()
    if not args.pd:
        print('Pd executable unavailable; runtime bank test not executed.',file=sys.stderr);return 2
    with tempfile.TemporaryDirectory(prefix='hexFM-banks-') as tmp:
        patch=Path(tmp)/'test.pd';make_patch(patch)
        result=subprocess.run([args.pd,'-nogui','-stderr','-noaudio','-path',str(ROOT),'-open',str(patch)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=120)
        print(result.stdout)
        if result.returncode:return result.returncode
        verify(result.stdout)
    return 0
if __name__=='__main__':raise SystemExit(main())
