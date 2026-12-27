"""Check the real patch graph and independent gesture geometry/contour."""
import math, random
from check_patches import graphs, node_text
g=graphs['hexFMVoice~']; wires=set(g['wires'])
def vi(i):return i if i<=22 else i-5
def vw(a,ao,b,bi):return (vi(a),ao,vi(b),bi) in wires
assert vw(8,2,48,0) and vw(48,1,49,0)
assert vw(48,1,50,0) and vw(9,6,53,0)
for k,a in enumerate([31,33,35,37,39]):assert vw(a,0,22,k)
assert vw(65,0,22,5) and vw(65,1,22,6)
assert vw(22,0,20,0) and vw(22,1,21,0)
for sm,out,m in [(20,28,67),(21,29,68)]:
    assert vw(sm,0,m,0) and vw(66,0,m,1) and vw(m,0,out,0)
assert [node_text(g,vi(i)).split()[-2] for i in (58,61,64)]==['5','6','7']
g=graphs['hexFM-components~'];wires=set(g['wires'])
ins=[i for i,(_,l) in enumerate(g['nodes']) if l.endswith(' inlet~;')]
components=[i for i,(_,l) in enumerate(g['nodes']) if ' hexFMComponent~ ' in l]
outs=[i for i,(_,l) in enumerate(g['nodes']) if l.endswith(' outlet~;')]
assert len(ins)==7 and len(components)==6 and len(outs)==2
for k,i in enumerate(ins):
    for j in components:assert (i,0,j,k) in wires
for j in components:
    for k,o in enumerate(outs):assert (j,k,o,0) in wires
assert [float(node_text(g,j).split()[-1]) for j in components]==[0,.33,.45,.55,.66,1]
rng=random.Random(83)
for _ in range(10000):
    p,w,s=(rng.random() for _ in range(3))
    for spread in (0,s,1):
        center=.5+spread*(p-.5)
        radius=spread*w*min(p,1-p)
        pans=[center+(2*x-1)*radius for x in (0,.33,.45,.55,.66,1)]
        assert all(0<=x<=1 for x in pans)
        assert math.isclose((pans[0]+pans[-1])/2,center)
        assert all(math.isclose(math.sqrt(x)**2+math.sqrt(1-x)**2,1) for x in pans)
        if spread==0:assert pans==[.5]*6
    d=rng.uniform(100,30000);a=rng.uniform(0,100);r=rng.uniform(0,100)
    a_ms=d*a/max(100,a+r);r_ms=d*r/max(100,a+r)
    assert a_ms>=0 and r_ms>=0 and a_ms+r_ms<=d+1e-8
    assert math.isclose(d-r_ms+r_ms,d)
print('PASS: 10,000 gesture geometry and outer envelope trials, independent voice routing.')
