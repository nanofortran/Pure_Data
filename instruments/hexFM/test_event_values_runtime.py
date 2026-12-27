"""Headless real-Pd check of independently recast duration and allocated-note endpoints."""
from pathlib import Path
import argparse,math,re,shutil,subprocess,tempfile,sys
ROOT=Path(__file__).resolve().parent
def make_patch(path):
    n=[];e=[]
    def o(s):
        i=len(n);n.append(f'#X obj {20+(i%7)*200} {20+(i//7)*45} {s};');return i
    def m(s):
        i=len(n);n.append(f'#X msg {20+(i%7)*200} {20+(i//7)*45} {s};');return i
    def c(a,b,ao=0,bi=0):e.append(f'#X connect {a} {ao} {b} {bi};')
    fm=o('hexFM-ui~');trace=o('print EVENT');marker=o('print TEST')
    c(fm,trace,2)
    start=o('loadbang');wait=o('delay 40');c(start,wait)
    cases=[('fixed',['preset','size 4600','60','dumpSelection'])]
    for i in range(16):
        cmds=(['panic','timbreMode 3','rampMode 0','timbreSeed 123'] if i==0 else [])+['60','dumpSelection']
        cases.append(('recast'+str(i),cmds))
    cases.append(('fixedreturn',['panic','timbreMode 0','60','dumpSelection']))
    trigger=o('t '+' '.join('b' for _ in range(len(cases)+1)));c(wait,trigger)
    for i,(name,commands) in enumerate(cases):
        t=o('t b b');c(trigger,t,len(cases)-i)
        label=m('symbol '+name);c(t,label,1);c(label,marker)
        cmd=m(r' \, '.join(commands));c(t,cmd);c(cmd,fm)
    end=o('delay 40');quit=m(r'\; pd quit');c(trigger,end);c(end,quit)
    path.write_text('\n'.join(['#N canvas 50 50 1500 1260 12;',*n,*e])+'\n')
def verify(log):
    errors=[l for l in log.splitlines() if re.search(r'(^error:|couldn.t create|connection failed|no such object|no method for|inlet: expected)',l,re.I)]
    assert not errors,errors
    records={};current=None
    tags=('eventInitial','eventRelated','eventDuration','timbreSelection','timbreResolved','timbreHex')
    for line in log.splitlines():
        if line.startswith('TEST: '):current=line.split()[-1];records[current]={}
        elif current and line.startswith('EVENT: '):
            parts=line.split()
            if len(parts)>1 and parts[1] in tags:records[current][parts[1]]=tuple(map(float,parts[2:]))
    def match(a,b):
        assert len(a)==len(b) and all(math.isclose(x,y,abs_tol=.01,rel_tol=1e-5) for x,y in zip(a,b)),(a,b)
    for name,record in records.items():
        assert set(record)==set(tags),(name,record)
        match(record['eventInitial'],record['timbreSelection'][2:])
        match(record['eventRelated'],record['timbreResolved'][2:])
        assert len(record['eventDuration'])==2
        match(record['eventDuration'][1:],record['eventInitial'][-1:])
        assert 100<=record['eventDuration'][1]<=30000
        assert record['timbreSelection'][0]==(2 if name.startswith('recast') else 0)
    recasts=[records['recast'+str(i)] for i in range(16)]
    assert len(set(r['eventDuration'][1] for r in recasts))>1
    assert len(set(r['eventInitial'][:5] for r in recasts))>1
    assert len(set(r['timbreHex'][2:7] for r in recasts))>1
    assert records['fixed']['eventInitial']==records['fixedreturn']['eventInitial']
    assert records['fixed']['eventDuration'][1]==records['fixedreturn']['eventDuration'][1]==4600
    print('PASS: fresh duration and spectral recasts per admitted note, actual endpoints and duration match, fixed template unchanged.')
def main():
    ap=argparse.ArgumentParser();ap.add_argument('--pd',default=shutil.which('pd') or shutil.which('puredata'));args=ap.parse_args()
    if not args.pd:print('Pd unavailable; real event-values runtime check not run.',file=sys.stderr);return 2
    with tempfile.TemporaryDirectory(prefix='hexFM-values-') as tmp:
        f=Path(tmp)/'test.pd';make_patch(f)
        p=subprocess.run([args.pd,'-nogui','-stderr','-noaudio','-path',str(ROOT),'-open',str(f)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=120)
        print(p.stdout)
        if p.returncode:return p.returncode
        verify(p.stdout)
    return 0
if __name__=='__main__':raise SystemExit(main())
