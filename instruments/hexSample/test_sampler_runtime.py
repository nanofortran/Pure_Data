"""Headless Pd integration: actual allocation, file metadata, note lifetimes, pan and reverse."""
from pathlib import Path
import argparse,math,re,shutil,subprocess,tempfile,wave,struct
ROOT=Path(__file__).resolve().parent
def main():
    ap=argparse.ArgumentParser();ap.add_argument('--pd',default=shutil.which('pd') or shutil.which('puredata'));a=ap.parse_args()
    if not a.pd:
        print('Pd executable unavailable; live test not run.');return 2
    with tempfile.TemporaryDirectory(prefix='hexsample-') as td:
        test=Path(td); wav=test/'test.wav'
        with wave.open(str(wav),'wb') as f:
            f.setparams((1,2,32000,32000,'NONE','not compressed'))
            f.writeframes(b''.join(struct.pack('<h',int(10000*math.sin(2*math.pi*220*i/32000))) for i in range(32000)))
        nodes=[];wires=[]
        def obj(x,y,s):nodes.append(f'#X obj {x} {y} {s};');return len(nodes)-1
        def msg(x,y,s):nodes.append(f'#X msg {x} {y} {s};');return len(nodes)-1
        def c(x,y,o=0,i=0):wires.append(f'#X connect {x} {o} {y} {i};')
        lb=obj(20,20,'loadbang');sam=obj(20,350,'hexSample~');pr=obj(700,400,'print SAMPLE');c(sam,pr,2)
        dsp=msg(20,55,r'\; pd dsp 1');c(lb,dsp)
        l=obj(20,1050,'env~ 256');r=obj(170,1050,'env~ 256');lf=obj(20,1080,'f');rf=obj(170,1080,'f');c(sam,l);c(sam,r,1);c(l,lf,0,1);c(r,rf,0,1)
        lp=obj(20,1120,'print LEFT');rp=obj(170,1120,'print RIGHT');c(lf,lp);c(rf,rp)
        def at(ms,cmd):
            d=obj(400,50+len(nodes)*15,f'delay {ms}');m=msg(550,50+len(nodes)*15,cmd);c(lb,d);c(d,m);c(m,sam)
        # 32000 frames at 32000 Hz: natural duration ~999.906 ms at MIDI root.
        at(50,fr'demo \, load 1 {wav} \, sample 1 \, mode 1 \, gainhex 1365 \, directionhex 1365 \, panhex 0 \, widthhex 1365 \, volume 0.35 \, note 60 120')
        d=obj(700,200,'delay 100');t=obj(700,230,'t b b');c(lb,d);c(d,t);c(t,lf,1);c(t,rf)
        at(250,r'panhex 1365 \, directionhex 0 \, note 72 90')
        d=obj(700,270,'delay 290');t=obj(700,300,'t b b');c(lb,d);c(d,t);c(t,lf,1);c(t,rf)
        at(420,r'directionhex 4095 \, dirmutation 700 \, dircurve 1 \, note 60 500')
        at(550,r'panic \, mode 0 \, directionhex 1365 \, '+r' \, '.join(['note 60 1000']*17))
        at(600,'panic')
        q=obj(900,250,'delay 650');m=msg(900,280,r'\; pd quit');c(lb,q);c(q,m)
        patch=test/'test.pd';patch.write_text('\n'.join(['#N canvas 20 20 1400 1300 12;',*nodes,*wires])+'\n')
        res=subprocess.run([a.pd,'-nogui','-stderr','-noaudio','-path',str(ROOT),'-open',str(patch)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=30)
    log=res.stdout;print(log)
    assert res.returncode==0
    assert not re.search(r"(^error:|couldn't create|connection failed|no such object|no method for)",log,re.M|re.I)
    assert re.search(r'SAMPLE: loaded 1 32000 32000 1',log),log
    voices=[list(map(float,x.split())) for x in re.findall(r'SAMPLE: voice (.*)',log)]
    assert len(voices)==19,voices # 3 initial + 16 admitted, the 17th dropped
    assert voices[0][:4]==[1,60,120,120] and voices[0][-1]==1
    assert math.isclose(voices[0][4],999.90625,rel_tol=1e-4)
    assert voices[1][:4]==[1,72,90,90] and voices[1][-1]==0
    assert math.isclose(voices[1][4],499.953125,rel_tol=1e-4)
    assert voices[2][:4]==[1,60,500,500] and voices[2][4:]==[700,3]
    assert 'SAMPLE: active 16' in log and 'SAMPLE: dropped' in log
    assert re.findall(r'SAMPLE: active (\d+)',log)[-1]=='0'
    left=list(map(float,re.findall(r'LEFT: ([-+.0-9eE]+)',log)))
    right=list(map(float,re.findall(r'RIGHT: ([-+.0-9eE]+)',log)))
    assert len(left)==len(right)==2
    assert left[0]>25 and right[0]<1 and right[1]>25 and left[1]<1,(left,right)
    print('Live sample loading, direction, pitch-rate, gated lifetime, voice allocation and stereo pan passed.')
    return 0
if __name__=='__main__':raise SystemExit(main())
