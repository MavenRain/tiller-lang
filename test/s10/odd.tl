def F : Type := Fx [5, 1]
def half : F := (fxDiv [F] 2) (fx [F] -7)
def test odd : Path F half (fx [F] -3) := refl
