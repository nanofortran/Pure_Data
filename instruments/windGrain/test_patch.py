"""Basic patch structure and numerical invariants (not a Pd runtime test)."""
import math
import random
import re
import wave
from pathlib import Path
here=Path(__file__).resolve().parent
def parse_canvases(lines):
    stack=[];done=[]
    for l in lines:
        if l.startswith('#N canvas '):stack.append(([],[]))
        elif l.startswith('#X restore '):
            done.append(stack.pop());stack[-1][0].append(l)
        elif l.startswith('#X connect '):stack[-1][1].append(l)
        elif l.startswith(('#X obj ','#X msg ','#X text ','#X floatatom ')):stack[-1][0].append(l)
    assert len(stack)==1
    return done+stack
for patch in here.glob('*.pd'):
    lines=patch.read_text().splitlines()
    assert lines[0].startswith('#N canvas ') and all(l.endswith(';') for l in lines)
    for nodes,wires in parse_canvases(lines):
        for line in wires:
            m=re.fullmatch(r'#X connect (\d+) (\d+) (\d+) (\d+);',line)
            assert m,line
            a,ao,b,bi=map(int,m.groups())
            assert a<len(nodes) and b<len(nodes),line
            assert not nodes[a].startswith('#X text') and not nodes[b].startswith('#X text'),line
    print(f'{patch.name}: all canvas connection indices valid')
rng=random.Random(17)
for _ in range(50000):
    frames=rng.randrange(8,16777217)
    sr=rng.choice((22050,44100,48000,96000))
    ms=rng.uniform(10,2000)
    ratio=2**(rng.uniform(-48,48)/12)
    pos=rng.random()
    pan=rng.random()
    span=min(max(0,frames-4),ms*ratio*sr/1000)
    start=1+pos*max(0,frames-4-span)
    end=start+span
    duration=1000*span/max(1,ratio*sr)
    assert 1<=start<=end<=frames-3+1e-8
    assert 0<duration<=ms+1e-8
    assert abs((math.sqrt(1-pan)**2+math.sqrt(pan)**2)-1)<1e-12
print("50,000 randomized interpolation bounds, durations and pan checks passed")
with wave.open(str(here/"demo.wav")) as w:
    assert (w.getnchannels(),w.getsampwidth(),w.getframerate(),w.getnframes())==(1,2,44100,264600)
print("Demo WAV header is valid")
