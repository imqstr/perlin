"""CPU model of the shader's clip-space transform and confidence gates."""
import math
import random
from pathlib import Path

# Inverse and product use row-major matrices here; the shader sees the same
# mathematical transform via the renderer's column-major matrix storage.
def matmul(a, b):
    return [[sum(a[i][k]*b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]

def mul(a, v):
    return [sum(a[i][j]*v[j] for j in range(4)) for i in range(4)]

def inv(a):
    w = [list(row) + [float(i==j) for j in range(4)] for i,row in enumerate(a)]
    for k in range(4):
        p = max(range(k,4), key=lambda i:abs(w[i][k]))
        w[p],w[k]=w[k],w[p]
        f=w[k][k]; w[k]=[x/f for x in w[k]]
        for i in range(4):
            if i!=k:
                f=w[i][k]; w[i]=[x-f*y for x,y in zip(w[i],w[k])]
    return [row[4:] for row in w]

n,f=0.05,1024.0
p=[[1.1,0,0,0],[0,1.95,0,0],[0,0,n/(f-n),n*f/(f-n)],[0,0,-1,0]]

def project(m, uv, depth):
    c=mul(m,[2*uv[0]-1,1-2*uv[1],depth,1])
    assert c[3]>0
    return (0.5+0.5*c[0]/c[3],0.5-0.5*c[1]/c[3]),c[2]/c[3]

def z(d): return n*f/(n+d*(f-n))
def safe(a,b): return (a<=1e-6)==(b<=1e-6) and abs(z(a)-z(b))<=max(.12,.10*min(z(a),z(b)))

r=random.Random(444)
for _ in range(5000):
    a=r.uniform(-.05,.05); co,si=math.cos(a),math.sin(a)
    delta=[[co,0,si,r.uniform(-.1,.1)],[0,1,0,0],[-si,0,co,r.uniform(-.1,.1)],[0,0,0,1]]
    transform=matmul(matmul(p,delta),inv(p)); back=inv(transform)
    uv=(r.uniform(.2,.8),r.uniform(.2,.8)); dist=r.uniform(2,1000)
    raw=(n*f/dist-n)/(f-n)
    mapped,d=project(transform,uv,raw)
    recovered,rd=project(back,mapped,d)
    assert max(abs(x-y) for x,y in zip(uv,recovered))<1e-10
    assert abs(raw-rd)<1e-10
    assert abs(z(raw)-dist)<1e-8
assert safe(0,0)
assert not safe(0,.01)
assert not safe(.05,.001)
assert safe(.01,.0105)
root=Path(__file__).resolve().parents[2]/'src/shaders/slang'
shader=(root/'framegen_shared.slang').read_text()
for name in ('framegen', 'framegen_motion'):
    source=(root/'programs'/f'{name}.slang').read_text()
    assert 'vsMain(' in source and 'fsMain(' in source and 'framegen_shared.slang' in source
assert 'u_genCurToNext' in shader and 'u_genNextToCur' in shader and 'u_genJitter' in shader
assert 'gl_FragColor = vec4(shown, 1.0);' in shader
assert 'aheadDepth' not in shader and 'behindDepth' not in shader
assert 'sameSurface(originalRaw, raw)' in shader
assert 'u_genPrevToCur' in shader and 'u_genNextToPrev' in shader
assert 'previousDepth' in shader and 'recoverHistory' in shader
# A history sample hidden by foreground may be recovered, but a vanished
# foreground object is not reusable. Check the reversed-Z direction.
def recoverable(expected, actual, original):
    return actual > expected and z(expected) > z(actual)*1.15 and z(expected) >= z(original)
assert recoverable(.002, .01, .005)
assert not recoverable(.01, .002, .005)
assert not recoverable(.002, .0021, .005)
# Match confidence policy: ambiguous colors and insufficient improvement
# must not be used to estimate motion. A distinct good match can be used.
def match_ok(initial, best, second):
    return best < .035 and initial-best > .025 and second-best > .012
assert match_ok(.15,.02,.08)
assert not match_ok(.15,.02,.025)
assert not match_ok(.04,.02,.08)
assert not match_ok(.15,.05,.09)
assert 'second - best > 0.012' in shader
# Temporal transform composition: camera history into the next frame.
for _ in range(500):
    prev=[[1,0,0,r.uniform(-.08,.08)],[0,1,0,0],[0,0,1,r.uniform(-.08,.08)],[0,0,0,1]]
    nxt=[[1,0,0,r.uniform(-.08,.08)],[0,1,0,0],[0,0,1,r.uniform(-.08,.08)],[0,0,0,1]]
    a=matmul(matmul(p,prev),inv(p)); b=matmul(matmul(p,nxt),inv(p))
    uv=(.4,.6); d=.01
    q,e=project(a,uv,d); expected,ed=project(b,q,e)
    actual,ad=project(matmul(b,a),uv,d)
    assert max(abs(x-y) for x,y in zip(expected,actual))<1e-10 and abs(ed-ad)<1e-10
print('5000 clip-space round trips, 500 temporal transforms and confidence-policy checks passed')

# Model the coarse and refined residual search with a smooth unique patch cost.
# This checks the search positions and confidence gates, not GPU texture sampling.
directions = [(1,0),(-1,0),(0,1),(0,-1),(1,1),(-1,1),(1,-1),(-1,-1)]
def search(cost, radius=24):
    initial = best = cost(0,0)
    if initial < .045: return None
    second, winner = 2., (0,0)
    for step in ((2,6) if radius == 8 else (4,radius*.5,radius-4)):
        for dx,dy in directions:
            x,y = dx*step,dy*step
            c = cost(x,y)
            if c < best: second,best,winner = best,c,(x,y)
            else: second = min(second,c)
    if not (best < .14 and initial-best > .025 and second-best > .012): return None
    for step in (2,1,.5):
        cx,cy = winner
        for dx,dy in directions:
            x,y = cx+dx*step,cy+dy*step
            if max(abs(x),abs(y)) > radius: continue
            c=cost(x,y)
            if c < best: best,winner = c,(x,y)
    return winner if best < .035 and initial-best > .025 else None
for cx,cy in [(12.5,-12.5),(-13,0),(0,21.5),(4.5,3.5)]:
    cost=lambda x,y:min(2., .015*((x-cx)**2+(y-cy)**2))
    assert search(cost)==(cx,cy)
assert search(lambda x,y: 0.) is None
assert search(lambda x,y: min(2.,.02*((abs(x)-12)**2+y*y))) is None
assert search(lambda x,y: 2.) is None
for step in range(-48,49):
    v = step / 2
    decoded = (round(((v * 2 + 128) / 255) * 255) - 128) * .5
    assert decoded == v
    for phase in (.25, 1/3, .5, 2/3, .75):
        assert decoded * phase == v * phase
assert 'round(flow.xy * 255.0)' in shader
print('residual motion search, ambiguous matches and 97 exact half-pixel offsets passed')

# Faster high-FPS searches and algebraically identical depth checks.
for radius, offsets in [(8, [(2.5, -2), (6, 0)]), (16, [(8.5, 8), (0, -13)])]:
    for cx, cy in offsets:
        assert search(lambda x,y: min(2., .025*((x-cx)**2+(y-cy)**2)), radius) == (cx,cy)
for _ in range(20000):
    a,b=r.random(),r.random()
    da,db=n+a*(f-n),n+b*(f-n)
    equivalent=(a<=1e-6)==(b<=1e-6) and n*f*abs(da-db)<=max(.12*da*db,.10*n*f*min(da,db))
    assert equivalent == safe(a,b)
assert 'u_gen.w < 0.5 && recoverHistory' in shader
assert 'u_gen.w > 0.5 && u_genHistory.w < 0.5' in shader
print('short-radius searches and 20000 reciprocal-depth equivalence checks passed')
