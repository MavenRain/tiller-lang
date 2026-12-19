def F : Type := Fx [8, 2]
def G : Type := Fx [8, 3]
def bad : F := (fxAdd [F]) (fx [F] 1) (fx [G] 1)
