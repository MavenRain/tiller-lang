def F : Type := Fx [8, 2]
def V : Type := Tensor [2] F
def bad : V := tensor [V] {fx [F] 3}
