"""Run the actual Pd mutation controller and trajectory scheduler headlessly."""
from pathlib import Path
import argparse,re,shutil,subprocess,tempfile,sys
from check_trajectories import verify_segments
ROOT=Path(__file__).resolve().parent
BASE=[(i*.4/5,.6,1) for i in range(6)]
fields=[BASE.copy() for _ in range(8)]
for field in fields:
    field[2]=(0,.5,2);field[4]=(.5,.5,.5)
fields[1][2]=(.2,.2,1);fields[1][4]=(0,1,2)
CASES=[('literal',0,-4.5,1000),('stable',0,1365,2000),('opposed',0,865,30000),('otherfield',1,865,30000),('allchanging',0,2730,100),('recycled',0,4095,2300)]
def make_patch(path):
    nodes=[];w=[]
    def o(s):
        i=len(nodes);nodes.append(f'#X obj {20+(i%7)*200} {20+(i//7)*45} {s};');return i
    def m(s):
        i=len(nodes);nodes.append(f'#X msg {20+(i%7)*200} {20+(i//7)*45} {s};');return i
    def c(a,b,ao=0,bi=0):w.append(f'#X connect {a} {ao} {b} {bi};')
    ctrl=o(r'hexFM-mutation \$0')
    command=o(r'r \$0-command')
    keys='mutationTime mutationStagger mutationCurve mutationLine mutationField mutationReset dumpMutation'.split()
    route=o('route '+' '.join(keys));c(command,route)
    for i,k in enumerate(keys):
        s=o(r's \$0-'+k);c(route,s,i)
    status=o(r'r \$0-status');pr=o('print CONFIG');c(status,pr)
    trajectories=[o(r'hexFM-trajectory \$0 '+str(i)+' 1') for i in range(2)]
    output=o('print SEG');marker=o('print TEST')
    for a in trajectories:c(a,output)
    load=o('loadbang');delay=o('delay 25');c(load,delay)
    trigger=o('t '+' '.join('b' for _ in range(len(CASES)+2)));c(delay,trigger)
    setup=m(r'mutationTime 60 \, mutationStagger 40 \, mutationCurve 1 \, mutationLine 3 0 50 2 \, mutationLine 5 50 50 0.5 \, mutationField mod 3 20 20 1 \, mutationField mod 5 0 100 2 \, dumpMutation')
    s=o(r's \$0-command');c(trigger,setup,len(CASES)+1);c(setup,s)
    for i,(label,field,q,duration) in enumerate(CASES):
        t=o('t b b');c(trigger,t,len(CASES)-i)
        mark=m('symbol '+label);c(t,mark,1);c(mark,marker)
        msg=m(f'{q} {duration}');c(t,msg);c(msg,trajectories[field])
    quit=m(r'\; pd quit');d=o('delay 20');c(trigger,d);c(d,quit)
    path.write_text('\n'.join(['#N canvas 50 50 1500 900 12;',*nodes,*w])+'\n')
def verify(log):
    errors=[l for l in log.splitlines() if re.search(r'(^error:|couldn.t create|connection failed|no such object|no method for|inlet: expected)',l,re.I)]
    assert not errors,errors
    groups={};active=None
    for l in log.splitlines():
        if l.startswith('TEST: '):active=l.split()[-1];groups[active]=[]
        elif active and l.startswith('SEG: '):groups[active].append(l[5:])
    for name,field,q,d in CASES:
        group=groups[name]
        assert group[0]=='stop',group
        segments=[tuple(map(float,l.removeprefix('list ').split())) for l in group[1:]]
        verify_segments(segments,q,d,fields[field])
    for i,key in enumerate(('Start','Duration','Curve')):
        line=next(l for l in log.splitlines() if l.startswith('CONFIG: mutation'+key+' '))
        vals=list(map(float,line.split()[2:]))
        expected=[row[i] for field in fields for row in field]
        assert len(vals)==48 and all(abs(a-b)<1e-5 for a,b in zip(vals,expected)),(key,vals,expected)
    print('PASS: real Pd field overrides, initial/related polarity, nonmonotonic trajectory and exact line timing.')
def main():
    ap=argparse.ArgumentParser();ap.add_argument('--pd',default=shutil.which('pd') or shutil.which('puredata'));args=ap.parse_args()
    if not args.pd:print('Pd unavailable; real trajectory runtime check not run.',file=sys.stderr);return 2
    with tempfile.TemporaryDirectory(prefix='hexFM-qtest-') as tmp:
        patch=Path(tmp)/'test.pd';make_patch(patch)
        r=subprocess.run([args.pd,'-nogui','-stderr','-noaudio','-path',str(ROOT),'-open',str(patch)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=60)
        print(r.stdout)
        if r.returncode:return r.returncode
        verify(r.stdout)
    return 0
if __name__=='__main__':raise SystemExit(main())
