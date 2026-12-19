def F : Type := Fx [8, 2]
def bad : Path F ((fxMul [F]) (fx [F] -5) (fx [F] 2)) (fx [F] -3) := refl
