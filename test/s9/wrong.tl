def F : Type := Fx [4, 1]
def half : F := (fxDiv [F] -2) (fx [F] -7)
def test wrong : Path F half (fx [F] 3) := refl
