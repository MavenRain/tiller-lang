def V : Type := Tensor [2] (Fx [8, 2])
def at : V -> Axis [2] -> Fx [8, 2] := tensorAt [V]
def bad : (x : V) -> Path V (tensor [V] {at x (coord [2] 0), at x (coord [2] 0)}) x := fun (x : V) => refl
