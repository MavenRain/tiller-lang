def F : Type := Fx [8, 2]
def V : Type := Tensor [1] F
def bad : V -> V -> V -> V := fun (w : V) => grad [V] (fun (v : V) => tensor [V] {(tensorAt [V]) w (coord [1] 0)})
