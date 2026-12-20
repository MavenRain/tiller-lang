def F : Type := Fx [8, 2]
def V : Type := Tensor [1] F
def T : Type := quot (cocell {at : Axis [1] -> F}) by Depth 1
def t : V -> T := fun (v : V) => pack T {at => (tensorAt [V]) v}
def f : V -> V := fun (v : V) => tensor [V] {(fxLookupD [T] 0 1) (t v) (t v) ((tensorAt [V]) v (coord [1] 0))}
def bad : V -> V -> V := grad [V] f
