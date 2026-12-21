# [allow-script] Requested NumPy comparison library.
"""Q11 reference operations for the one-block synthetic model."""

import numpy as np
from gguf import GGUFReader

ONE = 2048
EXP = np.array([38, 48, 62, 79, 102, 131, 168, 216, 277, 356, 457, 587,
                753, 967, 1242, 1595, 2048])
SMALL = [23170, 13377, 10362, 8758, 7723, 6986, 6426, 5983, 5620, 5316, 5056,
         4831, 4634, 4459, 4303, 4162, 4033, 3917, 3809, 3710, 3619, 3533,
         3454, 3380, 3310, 3245, 3183, 3124, 3069, 3017, 2967, 2919]
LARGE = [4096, 2365, 1832, 1548, 1365, 1235, 1136, 1058, 993, 940, 894, 854,
         819, 788, 761, 736, 713, 692, 673, 656, 640, 625, 611, 597, 585,
         574, 563, 552, 543, 533, 524, 516]


def clip(x):
    return np.clip(x, -32768, 32767)


def divide(x, divisor):
    q, r = np.divmod(x, divisor)
    up = (2 * r > divisor) | ((2 * r == divisor) & (q % 2 == 1))
    return clip(q + up)


def mul(x, y):
    return divide(x * y, ONE)


def dot(x, y):
    lanes = mul(x, y)
    while lanes.shape[-1] > 1:
        lanes = clip(lanes[..., ::2] + lanes[..., 1::2])
    return lanes[..., 0]


def norm(gain, x):
    power = max(32, clip(divide(dot(x, x), 4) + 1))
    y = SMALL[power // 32] if power < 1024 else LARGE[power // 1024]
    for _ in range(4):
        y = mul(y, clip(3072 - divide(mul(mul(power, y), y), 2)))
    return mul(mul(x, y), gain)


def exp_neg(x):
    index, r = np.divmod(np.clip(x, -8192, 0) + 8192, 512)
    square = mul(r, r)
    cubic = ONE + r + divide(square, 2) + divide(mul(square, r), 6)
    return mul(EXP[index], cubic)


def softmax(left, right):
    high = np.maximum(left, right)
    x, y = exp_neg(left - high), exp_neg(right - high)
    inv = ONE // 2
    for _ in range(4):
        inv = mul(inv, 2 * ONE - mul(x + y, inv))
    return mul(x, inv), mul(y, inv)


def rotate(x):
    a, b, c, d = x
    return clip(np.array([mul(a, 1107) - mul(b, 1723), mul(a, 1723) + mul(b, 1107),
                          c - mul(d, 20), mul(c, 20) + d]))


class Llama:
    def __init__(self, path):
        self.weights = {
            t.name: clip(np.rint(t.data * ONE)).astype(np.int64)
            for t in GGUFReader(path).tensors
        }

    def capture(self, piece):
        w = self.weights
        x = w["token_embd.weight"][piece]
        gain = w["blk.0.attn_norm.weight"]
        past, now = norm(gain, w["token_embd.weight"][1]), norm(gain, x)
        q = rotate(dot(w["blk.0.attn_q.weight"], now))
        k, v = w["blk.0.attn_k.weight"], w["blk.0.attn_v.weight"]
        a = divide(dot(q, dot(k, past)), 2)
        b = divide(dot(q, rotate(dot(k, now))), 2)
        p, s = softmax(a, b)
        context = clip(mul(dot(v, past), p) + mul(dot(v, now), s))
        h = clip(x + dot(w["blk.0.attn_output.weight"], context))
        z = norm(w["blk.0.ffn_norm.weight"], h)
        gate = dot(w["blk.0.ffn_gate.weight"], z)
        silu = mul(gate, softmax(0, gate)[1])
        hidden = mul(silu, dot(w["blk.0.ffn_up.weight"], z))
        return clip(h + dot(w["blk.0.ffn_down.weight"], hidden))

    def logits(self, h):
        w = self.weights
        return dot(w["output.weight"], norm(w["output_norm.weight"], h))
