def F : Type := Fx [8, 2]
def V : Type := Tensor [2] F
def bad : V -> F := fun (v : V) => (tensorAt [V]) v (coord [3] 1)
