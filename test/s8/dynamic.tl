def F : Type := Fx [8, 2]
def V : Type := Tensor [2] F
def B : Type := quot (cell {no, yes}) by Tags
def rank : B -> Axis [2] := fold B (Axis [2]) {no => coord [2] 0, yes => coord [2] 1}
def x : V -> F := fun (v : V) => (tensorAt [V]) v (coord [2] 0)
def f : V -> V := fun (v : V) => tensor [V] {x v, (tensorAt [V]) v (rank ((fxLt [F, B]) (x v) (fx [F] 0)))}
def bad : V -> V -> V := grad [V] f
