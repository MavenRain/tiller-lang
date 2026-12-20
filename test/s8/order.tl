def F : Type := Fx [4, 0]
def V : Type := Tensor [1] F
def Y : Type := Tensor [4] F
def read : V -> F := fun (v : V) => (tensorAt [V]) v (coord [1] 0)
def shifted : V -> F := fun (v : V) => (fxAdd [F]) (read v) (fx [F] 1)
def cancel : F -> F := fun (x : F) => (fxSub [F]) x x
def outputs : V -> F -> Y := fun (v : V) => fun (z : F) => tensor [Y] {z, (fxNeg [F]) (read v), (fxAdd [F]) (read v) (fx [F] 2), shifted v}
def direct : V -> Y := fun (v : V) => outputs v (fx [F] 0)
def bound : V -> Y := fun (v : V) => outputs v (cancel (shifted v))
def copied : V -> Y := fun (v : V) => outputs v ((fxSub [F]) (shifted v) (shifted v))
def origin : V := tensor [V] {fx [F] 0}
def seed : Y := tensor [Y] {fx [F] 1, fx [F] -7, fx [F] 7, fx [F] -7}
def high : V := tensor [V] {fx [F] 7}
def Views : Type := quot (cocell {direct : V, bound : V, copied : V}) by Depth 1
-- After cancellation the live contributions arrive as -7, 7, 7.
def test reachable : Path Views (pack Views {direct => (grad [V] direct) origin seed, bound => (grad [V] bound) origin seed, copied => (grad [V] copied) origin seed}) (pack Views {direct => high, bound => high, copied => high}) := refl
