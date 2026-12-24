"""CPU regression for continuous cloud coverage and Beer-Lambert integration."""
import math
import random
from pathlib import Path
root = Path(__file__).resolve().parents[2]
src = (root / 'src/shaders/slang/vv_common.slang').read_text()
assert 'return smoothstep(0.40, 0.62, blend)' in src
assert 'float density = extinction*coverage*profile;' in src
assert 'float alpha = 1.0-exp(-density*dt);' in src

def smooth(a,b,x):
    t=max(0,min(1,(x-a)/(b-a)))
    return t*t*(3-2*t)
def lerp(a,b,t): return a+(b-a)*t
def coverage(x,y,grid):
    x-=0.5; y-=0.5
    i,j=math.floor(x),math.floor(y)
    u,v=smooth(0,1,x-i),smooth(0,1,y-j)
    return smooth(.40,.62,lerp(lerp(grid[i,j],grid[i+1,j],u),lerp(grid[i,j+1],grid[i+1,j+1],u),v))
rng=random.Random(173)
for _ in range(10000):
    g={(i,j):rng.randint(0,1) for i in range(-2,4) for j in range(-2,4)}
    y=rng.uniform(-.49,1.49)
    assert abs(coverage(.5-1e-7,y,g)-coverage(.5+1e-7,y,g))<1e-9
    assert abs(coverage(y,.5-1e-7,g)-coverage(y,.5+1e-7,g))<1e-9
    g={k:1 for k in g}
    assert coverage(y,y,g)==1
    density=rng.uniform(0,2); distance=rng.uniform(0,40)
    n=rng.randint(4,18); a=1-math.exp(-density*distance/n)
    tr=1.; scatter=0.
    for i in range(n):
        scatter+=tr*a; tr*=1-a
    assert abs(tr-math.exp(-density*distance))<1e-12
    assert abs(scatter+tr-1)<1e-12
print('10000 continuous cloud boundary and transport cases passed')
