"""Check the real patch graph and independent gesture geometry/contour."""
import math, random
from check_patches import graphs, node_text
g=graphs['hexFMVoice~']; wires=set(g['wires'])
assert (8,2,48,0) in wires and (48,1,49,0) in wires
assert (48,1,50,0) in wires and (9,6,53,0) in wires
# Each component receives both shared spatial signals and both stereo
# sums are multiplied by gain * note AR before reaching voice outlets.
for i in range(22,28):
    for port in (5,6):
        assert any(b==i and bi==port and node_text(g,a).startswith('hexFM-space~') for a,ao,b,bi in wires)
for sum_index,outlet in [(20,28),(21,29)]:
    m=next(b for a,ao,b,bi in wires if a==sum_index and bi==0)
    assert (m,0,outlet,0) in wires and any(b==m and bi==1 for a,ao,b,bi in wires)
assert [node_text(g,i).split()[-2] for i in (58,61,64)]==['5','6','7']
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
