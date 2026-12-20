def F : Type := Fx [8, 2]
def V : Type := Tensor [1] F
def f : V -> F := fun (v : V) => (tensorAt [V]) v (coord [1] 0)
def bad : V -> V -> V := grad [V] f
