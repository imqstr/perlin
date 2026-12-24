"""Verify equivalence of the 9-tap Catmull-Rom filter with the old 16-tap filter.
Tests clamped borders too; GPU shader compilation is covered separately by CI.
"""
import math
import random


def weights(f):
    return (f * (-0.5 + f * (1.0 - 0.5 * f)),
            1.0 + f * f * (-2.5 + 1.5 * f),
            f * (0.5 + f * (2.0 - 1.5 * f)),
            f * f * (-0.5 + 0.5 * f))


def test():
    rng = random.Random(92714)
    for _ in range(10000):
        w, h = rng.randint(1, 10), rng.randint(1, 10)
        img = [[rng.random() for _ in range(w)] for _ in range(h)]
        def fetch(x, y):
            return img[max(0, min(h-1, y))][max(0, min(w-1, x))]
        def linear(x, y):
            ix, iy = math.floor(x), math.floor(y)
            fx, fy = x-ix, y-iy
            return ((1-fx)*(1-fy)*fetch(ix,iy)+fx*(1-fy)*fetch(ix+1,iy)
                    +(1-fx)*fy*fetch(ix,iy+1)+fx*fy*fetch(ix+1,iy+1))
        x, y = rng.random()*w-0.5, rng.random()*h-0.5
        bx, by = math.floor(x), math.floor(y)
        wx, wy = weights(x-bx), weights(y-by)
        ref = sum(fetch(bx+i-1,by+j-1)*wx[i]*wy[j] for i in range(4) for j in range(4))
        cx, cy = wx[1]+wx[2], wy[1]+wy[2]
        px, py = (bx-1,bx+wx[2]/cx,bx+2),(by-1,by+wy[2]/cy,by+2)
        ax, ay = (wx[0],cx,wx[3]),(wy[0],cy,wy[3])
        actual = sum(linear(px[i],py[j])*ax[i]*ay[j] for i in range(3) for j in range(3))
        assert abs(ref-actual) < 1e-12, (ref, actual)
    print('upscale bicubic selftest OK (10000 randomized images including borders)')


if __name__ == '__main__':
    test()
