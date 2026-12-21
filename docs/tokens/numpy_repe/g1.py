# [allow-script] Requested NumPy comparison library.
import numpy as np

from .base import clip, divide


def g1(model):
    states = np.stack([model.capture(i) for i in (3, 4, 5, 6)])
    warm, cool = np.split(states, 2)
    direction = clip(divide(warm.sum(0), 2) - divide(cool.sum(0), 2))
    np.testing.assert_array_equal(direction, [3169, 1610, -1264, 1246])
    return states, direction
