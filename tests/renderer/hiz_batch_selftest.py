"""Compare the tiled four-level reduction against one dispatch per mip.

This models the shader's group-local memory algorithm, not GPU execution.
"""
import random


def reduce_level(src):
    h, w = len(src), len(src[0])
    return [[min(src[y][x], src[y][min(x+1,w-1)],
                 src[min(y+1,h-1)][x], src[min(y+1,h-1)][min(x+1,w-1)])
             for x in range(0,w,2)] for y in range(0,h,2)]


def reference(src):
    levels = []
    while True:
        src = reduce_level(src)
        levels.append(src)
        if len(src) == len(src[0]) == 1:
            return levels


def batch(src, count, pad_identity=False):
    h, w = len(src), len(src[0])
    sizes = [((w-1 >> level)+1, (h-1 >> level)+1)
             for level in range(1,count+1)]
    results = [[[None]*dw for _ in range(dh)] for dw,dh in sizes]
    dw, dh = sizes[0]
    for gy in range(0,dh,8):
        for gx in range(0,dw,8):
            tile = [0]*64
            for ly in range(8):
                for lx in range(8):
                    px, py = gx+lx, gy+ly
                    if count == 1 and (px >= dw or py >= dh):
                        continue
                    if pad_identity and (px >= dw or py >= dh):
                        d = 65535  # identity for normalized 16-bit depth
                    else:
                        x, y = min(px,dw-1)*2, min(py,dh-1)*2
                        d = min(src[y][x], src[y][min(x+1,w-1)],
                                src[min(y+1,h-1)][x], src[min(y+1,h-1)][min(x+1,w-1)])
                    if count > 1:
                        tile[ly*8+lx] = d
                    if px<dw and py<dh:
                        results[0][py][px] = d
            for level in range(1,count):
                stride = 1 << (level-1)
                lw, lh = sizes[level]
                for ly in range(0,8,2*stride):
                    for lx in range(0,8,2*stride):
                        at = ly*8+lx
                        d = min(tile[at],tile[at+stride],tile[at+8*stride],tile[at+9*stride])
                        if level + 1 < count:
                            tile[at] = d
                        x, y = (gx+lx)>>level, (gy+ly)>>level
                        if x<lw and y<lh:
                            results[level][y][x] = d
    return results

rng = random.Random(8675309)
sizes = [(1,1),(1,127),(127,1),(2,2),(3,5),(15,17),(16,16),(17,17),(63,65),(128,127)]
sizes += [(rng.randint(1,127),rng.randint(1,127)) for _ in range(1000)]
for w,h in sizes:
    src = [[rng.randrange(65536) for _ in range(w)] for _ in range(h)]
    want = reference(src)
    for pad_identity in (False, True):
        got = []
        source = src
        while len(got)<len(want):
            levels = batch(source,min(4,len(want)-len(got)),pad_identity)
            got.extend(levels)
            source = levels[-1]
        assert want == got, (w,h,pad_identity)
print(f'{len(sizes)} depth pyramids: both clamped and identity-padded batches match every reference mip')
for w,h in [(1920,1080),(2560,1440),(3840,2160)]:
    levels = (max(w,h)-1).bit_length()
    print(f'{w}x{h}: {levels} -> {(levels+3)//4} dispatches and inter-dispatch/final barriers')
