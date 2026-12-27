"""Optional headless Pd integration test for three independent note fields."""
from pathlib import Path
import argparse, math, re, shutil, subprocess, tempfile, sys
from check_trajectories import binary
ROOT=Path(__file__).resolve().parent
def make_patch(path):
    nodes=[];edges=[]
    def obj(s,kind='obj'):
        i=len(nodes);nodes.append(f'#X {kind} {20+(i%6)*220} {20+(i//6)*50} {s};');return i
    def c(a,b,ao=0,bi=0):edges.append(f'#X connect {a} {ao} {b} {bi};')
    fm=obj('hexFM-ui~');pr=obj('print GESTURE');mark=obj('print TEST');c(fm,pr,2)
    load=obj('loadbang');wait=obj('delay 50');c(load,wait)
    cases=[
        ('fixed','noteGain 0.75, notePosition 0.25, noteWidth 0.5, 60'),
        ('packed','gainHex 2730, positionHex 4095, widthHex 1365, 60'),
        ('timing','mutationReset, gainTime 75, positionCurve 2, widthStagger 90, mutationField gain 3 10 20 3, dumpMutation, 60'),
    ]
    for i in range(12):
        cmd=('gestureSeed 42, gainCast 1, positionCast 1, noteWidth 0.5, ' if i==0 else '')+'60'
        cases.append(('auto'+str(i),cmd))
    tr=obj('t '+' '.join(['b']*(len(cases)+1)));c(wait,tr)
    for i,(label,cmds) in enumerate(cases):
        t=obj('t b b');c(tr,t,len(cases)-i)
        m=obj('symbol '+label,'msg');c(t,m,1);c(m,mark)
        m=obj(cmds.replace(', ',r' \, '),'msg');c(t,m);c(m,fm)
    delay=obj('delay 50');quit=obj(r'\; pd quit','msg');c(tr,delay);c(delay,quit)
    path.write_text('\n'.join(['#N canvas 50 50 1500 900 12;',*nodes,*edges])+'\n')
def verify(log):
    errors=[l for l in log.splitlines() if re.search(r'(^error:|couldn.t create|connection failed|no such object|no method for|inlet: expected)',l,re.I)]
    assert not errors,errors
    rows={};current=None
    for l in log.splitlines():
        if l.startswith('TEST: '):current=l.split()[-1];rows[current]={}
        elif current and l.startswith('GESTURE: '):
            _,key,*values=l.split()
            if key.startswith('gesture') or key in ('mutationStart','mutationDuration','mutationCurve'):
                rows[current][key]=[float(v) for v in values]
    def near(a,b):
        assert len(a)==len(b) and all(math.isclose(x,y,abs_tol=1e-5) for x,y in zip(a,b)),(a,b)
    for rec in rows.values():
        q=rec['gestureHex']
        near(rec['gestureInitial'],[-v-1 if v<0 else binary(int(v))/63 for v in q])
        near(rec['gestureRelated'],[-v-1 if v<0 else binary(int(v),True)/63 for v in q])
    near(rows['fixed']['gestureInitial'],[.75,.25,.5])
    near(rows['packed']['gestureHex'],[2730,4095,1365])
    timing=rows['timing'];starts=[.4*i/5 for i in range(6)]*8;dur=[.6]*48;curve=[1]*48
    dur[30:36]=[.75]*6;curve[36:42]=[2]*6;starts[42:48]=[.9*i/5 for i in range(6)]
    starts[32]=.1;dur[32]=.2;curve[32]=3
    for key,expected in [('mutationStart',starts),('mutationDuration',dur),('mutationCurve',curve)]:near(timing[key],expected)
    auto=[rows['auto'+str(i)]['gestureHex'] for i in range(12)]
    assert len({r[0] for r in auto})>1 and len({r[1] for r in auto})>1
    assert all(r[2]==-1.5 for r in auto)
    print('PASS: actual admitted-note Q, endpoint and independent mutation settings.')
def main():
    p=argparse.ArgumentParser();p.add_argument('--pd',default=shutil.which('pd') or shutil.which('puredata'));args=p.parse_args()
    if not args.pd:print('Pd unavailable; real gesture runtime check not run.',file=sys.stderr);return 2
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)/'test.pd';make_patch(path)
        run=subprocess.run([args.pd,'-nogui','-stderr','-noaudio','-path',str(ROOT),'-open',str(path)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=120)
        print(run.stdout)
        if run.returncode:return run.returncode
        verify(run.stdout)
    return 0
if __name__=='__main__':raise SystemExit(main())
