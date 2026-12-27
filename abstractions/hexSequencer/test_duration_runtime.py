"""Run a headless Pd regression for duration-bank independence and event order."""
from pathlib import Path
import argparse,re,shutil,subprocess,tempfile,math
ROOT=Path(__file__).resolve().parent
def main():
    ap=argparse.ArgumentParser();ap.add_argument('--pd',default=shutil.which('pd') or shutil.which('puredata'));a=ap.parse_args()
    if not a.pd:
        print('Pd executable unavailable; live test not run.');return 2
    # Init, repeat=1 stable repeated pitch, fixed duration, independent reseed/cast, then repeat=0.
    patch=r'''#N canvas 0 0 900 650 12;
#X obj 20 20 loadbang;
#X obj 20 50 delay 50;
#X obj 20 80 t b b b b;
#X obj 20 420 hexSequencer;
#X msg 340 120 stop \, direction 0 \, mode 1 \, repeat 1 \, collective 1 1 1 1 1 1 1 1 \, pitchseed 19 \, castPitches \, durationseed 42 \, castDurations \, durationMin 250 \, durationMax 250 \, step \, step \, dumpPitches;
#X msg 220 175 durationMin 50 \, durationMax 30000 \, durationseed 43 \, castDurations \, dumpPitches \, step;
#X msg 110 230 repeat 0 \, step \, step;
#X obj 20 275 delay 20;
#X msg 20 310 \; pd quit;
#X obj 20 900 print MIDI;
#X obj 200 900 print DURATION;
#X obj 380 900 print EVENT;
#X obj 560 900 print NOTE;
#X obj 740 900 print STATUS;
#X connect 0 0 1 0;
#X connect 1 0 2 0;
#X connect 2 3 4 0;
#X connect 2 2 5 0;
#X connect 2 1 6 0;
#X connect 2 0 7 0;
#X connect 7 0 8 0;
#X connect 4 0 3 0;
#X connect 5 0 3 0;
#X connect 6 0 3 0;
#X connect 3 0 9 0;
#X connect 3 7 10 0;
#X connect 3 8 11 0;
#X connect 3 9 12 0;
#X connect 3 6 13 0;
'''
    with tempfile.TemporaryDirectory() as td:
        f=Path(td)/'duration.pd';f.write_text(patch)
        r=subprocess.run([a.pd,'-nogui','-stderr','-noaudio','-path',str(ROOT),'-open',str(f)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=30)
    print(r.stdout)
    assert r.returncode==0
    assert not re.search(r"(^error:|couldn't create|connection failed|no such object|no method for)",r.stdout,re.M|re.I)
    lines=[l for l in r.stdout.splitlines() if l.startswith(('MIDI:','DURATION:','NOTE:','EVENT:'))]
    assert len(lines)==12,lines
    for i in range(0,len(lines),4):
        m,d,n,b=lines[i:i+4];assert m.startswith('MIDI:') and d.startswith('DURATION:') and n.startswith('NOTE: note ') and b=='EVENT: bang'
        pitch=float(m.split()[1]);dur=float(d.split()[1]);np,nd=map(float,n.split()[2:])
        assert math.isclose(np,pitch) and math.isclose(nd,dur)
        assert (dur==250 if i<8 else 50-1e-3<=dur<=30000+1e-3)
    pitch_tables=[l for l in r.stdout.splitlines() if l.startswith('STATUS: pitchTables ')]
    assert pitch_tables[-1]==pitch_tables[-2],pitch_tables
    duration_tables=[l for l in r.stdout.splitlines() if l.startswith('STATUS: durationTables ')]
    assert len(duration_tables)>=3 and duration_tables[-1]!=duration_tables[-2],duration_tables
    print('Duration-bank independence, repeated-note behavior and pitch/duration/note/bang order passed.')
    return 0
if __name__=='__main__':raise SystemExit(main())
