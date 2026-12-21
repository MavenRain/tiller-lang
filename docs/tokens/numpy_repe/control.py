# [allow-script] Requested NumPy comparison library.
"""Activation and output-axis edits for the Q11 fixture."""

import numpy as np

from .base import clip, dot, mul


def inject(h, direction, gain):
    return clip(h + mul(direction, gain))


def ablate(h, unit):
    return clip(h - mul(unit, dot(h, unit)))


def orthogonalise(weights, unit):
    return np.stack([ablate(col, unit) for col in weights.T], axis=1)
