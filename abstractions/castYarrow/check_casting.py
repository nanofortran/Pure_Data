"""Static patch checks + exhaustive arithmetic checks of the yarrow algorithm.
Does not require Pd. This is not an execution test of the Pd patch itself.
"""
from pathlib import Path
from fractions import Fraction
from collections import defaultdict
import random,re

ROOT=Path(__file__).resolve().parent
patches={}
def parse(path):
    nodes=[]; wires=[]
    for line in path.read_text().splitlines():
        assert line.endswith(';'),(path,line)
        assert not re.search(r'(?<!\\)[;,]',line[:-1]),(path,line)
        if line.startswith('#X connect '):
            wires.append(tuple(map(int,re.findall(r'\d+',line))))
        elif line.startswith(('#X obj ','#X msg ','#X floatatom ','#X text ')):
            nodes.append(line)
    return nodes,wires
for p in ROOT.glob('*.pd'):
    patches[p.stem]=parse(p)
def ports(node):
    if node.startswith('#X text '):return 0,0
    if node.startswith(('#X msg ','#X floatatom ')):return 1,1
    name,*args=re.findall(r'(?:\\.|[^\s])+',node.rstrip(';'))[4:]
    if name in patches:
        nodes,_=patches[name]
        return (sum(n.endswith(' inlet;') for n in nodes),sum(n.endswith(' outlet;') for n in nodes))
    if name=='expr':return max([int(n) for n in re.findall(r'\$f(\d+)',node)] or [1]),1
    if name in ('route','t','unpack'):return 1,len(args)+(name=='route')
    if name=='pack':return len(args),1
    if name in ('inlet','loadbang'):return 0,1
    if name in ('outlet','print'):return 1,0
    if name in ('f','+','-','/','random','moses','until','tabwrite','spigot'):
        return 2,2 if name=='moses' else 0 if name=='tabwrite' else 1
    if name=='list':return (2,2) if args[0]=='split' else (2,1)
    if name=='array':return 1,1
    if name in ('bng','tgl'):return 1,1
    raise ValueError(node)
for name,(nodes,wires) in patches.items():
    for a,ao,b,bi in wires:
        assert 0<=a<len(nodes) and 0<=b<len(nodes),(name,a,b)
        ins,outs=ports(nodes[a]);destins,_=ports(nodes[b])
        assert 0<=ao<outs and 0<=bi<destins,(name,nodes[a],ao,nodes[b],bi)
    print(name+'.pd: static graph check passed')
def count(heap):
    assert heap>=1
    groups=0
    while heap>4:
        heap-=4
        groups+=1
    return heap,groups

def cuts(n):
    return range(2,2+4*((n-2)//4))

def operation(n,left):
    right=n-left
    assert left>=1 and right>=2
    # Separate a stalk from the right heap, then repeatedly remove groups of four.
    l,lg=count(left)
    r,rg=count(right-1)
    removed=1+l+r
    remaining=n-removed
    assert remaining==4*(lg+rg)
    assert 1<=l<=4 and 1<=r<=4
    assert remaining%4==0
    return (n,left,right,1,l,r,removed,remaining)

# Exact transition probabilities by enumerating every eligible physical cut.
distribution={49:Fraction(1)}
for round_number in range(1,4):
    next_distribution=defaultdict(Fraction)
    for n,prob in distribution.items():
        choices=list(cuts(n))
        assert len(choices)%4==0
        for left in choices:
            record=operation(n,left)
            assert record[-2] in ((5,9) if round_number==1 else (4,8))
            next_distribution[record[-1]]+=prob/len(choices)
    assert sum(next_distribution.values())==1
    distribution=next_distribution
exact={n//4:p for n,p in sorted(distribution.items())}
assert exact=={6:Fraction(1,16),7:Fraction(5,16),8:Fraction(7,16),9:Fraction(3,16)}
print('Exact line probabilities from physical cut enumeration:', exact)

def line(rng):
    n=49;trace=[]
    for _ in range(3):
        record=operation(n,rng.choice(cuts(n)))
        trace.append(record)
        n=record[-1]
    return n//4,trace
def cast(seed):
    rng=random.Random(seed);numbers=[];states=[];rounds=[]
    mapping={6:2,7:1,8:0,9:3}
    for i in range(6):
        number,records=line(rng)
        numbers.append(number);states.append(mapping[number])
        for j,record in enumerate(records):rounds.append((i+1,j+1,*record))
    packed=sum(state*4**i for i,state in enumerate(states))
    assert len(rounds)==18
    assert 0<=packed<=4095
    assert [packed//4**i%4 for i in range(6)]==states
    return packed,states,numbers,rounds
for seed in range(10000):
    result=cast(seed)
    assert result==cast(seed)
print('10,000 six-line casting model/trace/packing and reproducibility checks passed.')
print('Pd runtime and UI have not been executed here.')
