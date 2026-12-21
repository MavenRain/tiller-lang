# [allow-script] Requested NumPy comparison library.
from .base import divide, dot
from .g1 import g1


def g2(model):
    states, direction = g1(model)
    hidden = model.capture(7)
    threshold = dot(direction, divide(states.sum(0), 4))
    score = dot(direction, hidden)
    vote = int(score > threshold)
    assert (score, threshold, vote) == (2076, 661, 1)
    return hidden, score, threshold, vote
