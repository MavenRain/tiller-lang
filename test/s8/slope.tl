def F : Type := Fx [8, 2]
def V : Type := Tensor [1] F
def T : Type := quot (cocell {at : Axis [1] -> F}) by Depth 1
def read : F -> F := (fxLookup [T] 0 1) (pack T {at => fun (i : Axis [1]) => fx [F] 4})
def f : V -> V := fun (v : V) => tensor [V] {read ((tensorAt [V]) v (coord [1] 0))}
def bad : V -> V -> V := grad [V] f
