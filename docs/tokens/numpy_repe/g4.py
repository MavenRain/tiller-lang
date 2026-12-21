# [allow-script] Requested NumPy comparison library.
import numpy as np

from .base import ONE, dot
from .control import ablate


def g4(model):
    unit = np.array([1, -1, 1, 1]) * (ONE // 2)
    residual = ablate(model.capture(3), unit)
    remaining = dot(residual, unit)
    assert (dot(unit, unit), residual.tolist(), remaining) == (ONE, [1770, 980, -1139, 352], 1)
    return residual, remaining
