"""Optional real-Pd integration check. Starts and quits a separate headless process."""
import argparse
from pathlib import Path
import tempfile
import shutil
import subprocess
import re
import sys
ROOT=Path(__file__).resolve().parent
def make_patch(path):
    nodes=[];edges=[]
    def o(x,y,s):nodes.append(f'#X obj {x} {y} {s};');return len(nodes)-1
    def m(x,y,s):nodes.append(f'#X msg {x} {y} {s};');return len(nodes)-1
    def c(a,b,ao=0,bi=0):edges.append(f'#X connect {a} {ao} {b} {bi};')
    fm=o(20,300,'hexFM-ui~');seq=o(20,20,'hexSequencer');c(seq,fm)
    status=o(720,710,'print FM_STATUS');c(fm,status,2)
    ramp=o(750,300,'hexRamp');rp=o(750,340,'print RAMP');c(ramp,rp)
    bits=o(950,300,'bits2int');bp=o(950,340,'print BITS');c(bits,bp)
    env=o(20,700,'env~ 1024');c(fm,env)
    threshold=o(20,735,'moses 30');c(env,threshold)
    sp=o(120,770,'spigot 1');c(threshold,sp,1)
    tr=o(120,805,'t f b');c(sp,tr)
    zero=m(260,805,'0');c(tr,zero,1);c(zero,sp,0,1)
    lev=o(120,840,'print AUDIO_LEVEL');c(tr,lev)
    load=o(740,20,'loadbang')
    # Wait for parent loadbangs and voice initialization.
    first=o(740,55,'delay 80');c(load,first)
    tt=o(740,90,'t b b b b');c(first,tt)
    dsp=m(740,125,r'\; pd dsp 1');c(tt,dsp,3)
    b=m(950,125,'0 1 2 3 0 1');c(tt,b,2);c(b,bits)
    r=m(750,165,r'seed 42 \, bang \, seed 42 \, bang');c(tt,r,1);c(r,ramp)
    start=m(750,205,r'preset \, dumpRamps \, size 250 \, volume 0.5 \, noteGain 1 \, notePosition 0.5 \, noteWidth 1 \, noteAttack 0 \, noteRelease 0 \, 60');c(tt,start);c(start,fm)
    # First note should be released before exhaustion test.
    second=o(740,390,'delay 450');c(load,second)
    nt=o(740,425,'t b b b');c(second,nt)
    pre=m(950,460,r'panic \, seed 41 \, castRamp \, dumpRamps \, size 1000');c(nt,pre,2);c(pre,fm)
    sixty=m(840,460,'65');u=o(840,495,'until');n=m(840,530,'60');c(nt,sixty,1);c(sixty,u);c(u,n);c(n,fm)
    # Panic after saturation; verify count falls to 0 and no stale timer.
    panic=m(740,460,'panic');c(nt,panic);c(panic,fm)
    third=o(740,570,'delay 650');c(load,third)
    nt2=o(740,605,'t b b');c(third,nt2)
    sz=m(880,640,'size 200');c(nt2,sz,1);c(sz,fm)
    sm=m(740,640,r'stop \, direction 0 \, root 60 \, mode 0 \, repeat 1 \, collective 1 2 0 3 1 0 \, step \, step \, step');c(nt2,sm);c(sm,seq)
    end=o(960,735,'delay 1550');c(load,end)
    quitmsg=m(960,770,r'\; pd quit');c(end,quitmsg)
    path.write_text('\n'.join(['#N canvas 40 40 1500 960 12;',*nodes,*edges])+'\n')
def verify(output,allow_no_audio=False):
    errs=[l for l in output.splitlines() if re.search(r'(^error:|couldn.t create|connection failed|no such object|no method for|inlet: expected)',l,re.I)]
    assert not errs,errs
    assert re.search(r'^BITS:\s+42(?:\.0+)?$',output,re.M),output
    raw=re.findall(r'^RAMP:\s+(.+)$',output,re.M)
    assert len(raw)==2,raw
    rows=[list(map(float,line.split())) for line in raw]
    assert rows[0]==rows[1],'reseed must reproduce all 36 ticks'
    for row in rows:
        assert len(row)==36 and all(0<=v<=63 and v==int(v) for v in row),row
        for i in range(0,36,6):assert row[i:i+6]==sorted(row[i:i+6])
    # The graph dump contains the exact list fed to each display, not a separate
    # reread of the raw source. Validate both a fixed preset and a seeded cast.
    dumps=re.findall(r'^FM_STATUS:\s+ramp\s+([^\n]+)$',output,re.M)
    assert len(dumps)==12,dumps
    preset=[23,28,30,50,58,63,7,23,26,35,47,53,11,25,32,35,55,59,26,39,45,60,60,62,3,5,25,33,60,62,13,28,47,51,57,60]
    for batch,expected in zip([dumps[:6],dumps[6:]], [preset,rows[0]]):
        indexed={}
        for row in batch:
            vals=list(map(float,row.split()))
            assert len(vals)==7 and vals[0] in range(1,7),row
            indexed[int(vals[0])]=vals[1:]
        assert set(indexed)==set(range(1,7)),indexed
        assert [v for i in range(1,7) for v in indexed[i]]==expected,indexed

    assert len(re.findall(r'^FM_STATUS:\s+dropped$',output,re.M))==1,output
    active=list(map(int,re.findall(r'^FM_STATUS:\s+active\s+(\d+)$',output,re.M)))
    assert any(active[i:i+65]==list(range(1,65))+[0] for i in range(len(active)-64)),active
    assert active[-1]==0,active
    level=re.search(r'^AUDIO_LEVEL:\s+([0-9.+eE-]+)$',output,re.M)
    if not level and allow_no_audio:
        print('Pd control integration PASS. Audio clock did not report a level.')
    else:
        assert level and float(level.group(1))>=30,'No measurable signal. Ensure Pd can run DSP in headless mode or try --control-only.'
        print('Pd control and non-silent audio integration PASS.')
def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('--pd',default=shutil.which('pd') or shutil.which('puredata'))
    ap.add_argument('--control-only',action='store_true',help='accept absence of audio-clock measurement')
    args=ap.parse_args()
    if not args.pd:
        print('Pd executable unavailable; real-runtime test not run.',file=sys.stderr);return 2
    with tempfile.TemporaryDirectory(prefix='hexFM-test-') as tmp:
        f=Path(tmp)/'test.pd';make_patch(f)
        result=subprocess.run([args.pd,'-nogui','-stderr','-noaudio','-path',str(ROOT),'-open',str(f)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=60)
        print(result.stdout)
        if result.returncode:return result.returncode
        verify(result.stdout,args.control_only)
    return 0
if __name__=='__main__':raise SystemExit(main())
