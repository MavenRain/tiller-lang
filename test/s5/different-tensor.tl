def F : Type := Fx [8, 2]
def V : Type := Tensor [2] F
def bad : (x : F) -> Path V (tensor [V] {x, fx [F] 2}) (tensor [V] {x, fx [F] 3}) := fun (x : F) => refl
