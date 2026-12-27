"""Optional integration test. Runs a separate headless Pd process, then exits it."""
from pathlib import Path
import argparse
import shutil
import subprocess
import tempfile
import re
import sys
ROOT=Path(__file__).resolve().parent
EXAMPLE='collective 1 2 0 3 1 0'
cases=[
    ('direction',['stop','direction 0','mode 0','root 60','registers 1','repeat 1','seed 42','pitchseed 42','castPitches',EXAMPLE]+['step']*8+['dump','step','dumpPitches']),
    ('polarity',['direction 0','mode 1',EXAMPLE]+['step']*8+['dump']),
    ('duplicate',['direction 0','mode 1','repeat 0','collective 1 2 1 1 3 1 1']+['step']*4),
    ('repeat',['direction 0','mode 1','repeat 1','collective 1 2 1 1 3 1 1']+['step']*4),
    ('invalid',['direction 0','collective 1 0 1 0','collective 1 4 0','collective foo','collective 1 0.5','dump','step']),
    ('reverse',['direction 1','mode 0','collective 0 1 0']+['step']*3),
    ('singleton',['direction 0','mode 0','collective 2','step','dump','step']),
    ('independent',['direction 0','mode 0',EXAMPLE,'step','dump','pitchseed 43','castPitches','dump','step','dumpPitches','castA','castB','pitchseed 43','castPitches','cast','dumpPitches']),
    ('registers',['direction 0','mode 1','root 80','registers 4',EXAMPLE]+['step']*8),
]
def make_patch(path):
    nodes=[]; wires=[]
    def obj(x,y,s): nodes.append(f'#X obj {x} {y} {s};'); return len(nodes)-1
    def msg(x,y,s): nodes.append(f'#X msg {x} {y} {s};');return len(nodes)-1
    def conn(a,b,ao=0,bi=0): wires.append(f'#X connect {a} {ao} {b} {bi};')
    load=obj(20,20,'loadbang'); delay=obj(20,50,'delay 20')
    trigger=obj(20,80,'t '+' '.join('b' for _ in range(len(cases)+1)))
    seq=obj(20,380,'hexSequencer'); status=obj(350,700,'print TRACE'); pitch=obj(20,700,'print NOTE')
    mark=obj(750,350,'print TEST')
    conn(load,delay);conn(delay,trigger);conn(seq,status,6);conn(seq,pitch)
    for i,(name,commands) in enumerate(cases):
        tt=obj(20+i*120,120,'t b b'); label=msg(20+i*120,155,name)
        m=msg(20+i*120,200,r' \, '.join(commands))
        conn(trigger,tt,len(cases)-i);conn(tt,label,1);conn(label,mark);conn(tt,m);conn(m,seq)
    done=obj(20,740,'delay 10'); quitmsg=msg(20,775,r'\; pd quit');conn(trigger,done);conn(done,quitmsg)
    path.write_text('\n'.join(['#N canvas 30 30 1500 880 12;',*nodes,*wires])+'\n')
def assert_log(output):
    groups={}; active=None
    for line in output.splitlines():
        if line.startswith('TEST: '):
            active=line.split(': ',1)[1].strip(); groups[active]=[]
        elif active and (line.startswith('TRACE: ') or line.startswith('NOTE: ')):groups[active].append(line)
    def steps(name): return [tuple(map(int,l.split()[2:])) for l in groups[name] if l.startswith('TRACE: step ')]
    def notes(name): return [int(l.split()[1]) for l in groups[name] if l.startswith('NOTE: ')]
    def traces(name):return [l.removeprefix('TRACE: ') for l in groups[name] if l.startswith('TRACE: ')]
    def tables(name):
        rows=[tuple(map(int,l.split()[1:])) for l in traces(name) if l.startswith('pitchTables ')]
        assert all(len(row)==8 and all(0<=v<=63 for v in row) for row in rows)
        return rows
    original,post_recast=tables('direction')
    assert post_recast==original
    def check_pitches(name,table,mode=0,root=60,registers=1):
        for j,raw,resolved,after,note,remaining,complete in steps(name):
            before=after if raw<2 else 1-after
            parity=before if mode==0 else int(raw in (0,2))
            n=table[4*parity+raw]
            assert note==root+2*(n%6)+parity+12*((n//6)%registers)
    expected=[(0,1,1,0,2,0),(1,2,1,1,1,0),(0,1,1,1,1,0),(5,0,0,1,1,0),(4,1,1,1,1,0),(3,3,0,0,0,0),(4,1,1,0,0,0),(5,0,0,0,0,1)]
    assert [s[:4]+s[5:] for s in steps('direction')[:8]]==expected
    assert len(steps('direction'))==9
    d=traces('direction')
    assert 'collective 1 1 0 0 1 0' in d
    assert d.index('stasis')<d.index('complete')
    assert sum(l.startswith('collective ') for l in d)==3
    for name,mode in [('direction',0),('polarity',1),('duplicate',1),('repeat',1),('invalid',1),('reverse',0),('singleton',0)]:
        check_pitches(name,original,mode)
        if name not in ('duplicate',):
            assert notes(name)==[s[4] for s in steps(name)]
    raw=[s[4] for s in steps('duplicate')]
    assert notes('duplicate')==[n for i,n in enumerate(raw) if i==0 or n!=raw[i-1]]
    assert traces('invalid').count('error invalid_collective')==3
    assert traces('invalid').count('collective 1 0 1 0')==2
    assert [s[0] for s in steps('reverse')]==[2,1,0]
    assert steps('singleton')[0][:4]==(0,2,1,1)
    assert 'collective 1' in traces('singleton')
    first,dump,a,b,reseed,after_cast=tables('independent')
    assert first==dump==reseed==after_cast
    assert a[4:]==first[4:] and b[:4]==a[:4]
    collectives=[l for l in traces('independent') if l.startswith('collective ')]
    assert collectives[0]==collectives[1]==collectives[2]=='collective 1 2 0 3 1 0'
    assert [s[:4] for s in steps('independent')]==[(0,1,1,0),(1,2,1,1)]
    assert steps('independent')[0][4]==60+2*(original[1]%6)
    assert steps('independent')[1][4]==60+2*(first[2]%6)
    check_pitches('registers',reseed,1,80,4)
    # Pd must not report object creation, connection, or message errors.
    errors=[l for l in output.splitlines() if re.search(r'(^error:|couldn.t create|connection failed|no such object|no method for)',l,re.I)]
    assert not errors,errors
    print('All Pd integration checks passed.')
def main():
    ap=argparse.ArgumentParser();ap.add_argument('--pd',default=shutil.which('pd') or shutil.which('puredata'));args=ap.parse_args()
    if not args.pd:
        print('Pd executable unavailable; runtime check not executed.',file=sys.stderr);return 2
    with tempfile.TemporaryDirectory(prefix='hexseq-test-') as tmp:
        path=Path(tmp)/'headless-test.pd';make_patch(path)
        result=subprocess.run([args.pd,'-nogui','-stderr','-noaudio','-path',str(ROOT),'-open',str(path)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=30)
        print(result.stdout)
        if result.returncode:return result.returncode
        assert_log(result.stdout)
    return 0
if __name__=='__main__':raise SystemExit(main())
