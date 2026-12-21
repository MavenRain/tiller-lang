# [allow-script] Requested NumPy comparison library.
from .base import ONE, clip
from .control import inject


def g3(model):
    blue, red = model.capture(5), model.capture(3)
    shifted = inject(blue, clip(red - blue), ONE // 2)
    original = model.logits(blue).argmax()
    changed = model.logits(shifted).argmax()
    assert (shifted.tolist(), original, changed) == ([523, -151, -12, 251], 6, 2)
    return shifted, original, changed
