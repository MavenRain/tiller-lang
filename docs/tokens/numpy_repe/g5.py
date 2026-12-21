# [allow-script] Requested NumPy comparison library.
import numpy as np

from .base import ONE, dot
from .control import orthogonalise


def g5(model):
    unit = np.array([1, -1, 1, 1]) * (ONE // 2)
    clean = orthogonalise(model.weights["blk.0.attn_output.weight"], unit)
    leakage = dot(clean.T, unit)
    assert (dot(unit, unit), leakage.tolist()) == (ONE, [0, 0, 0, 0])
    return clean, leakage
