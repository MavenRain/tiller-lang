def F : Type := Fx [8, 2]
def Sample : Type := Tensor [3] F
def Curve : Type := quot (cocell {answer : Axis [3] -> F}) by Depth 1
def table : Sample -> Curve := fun (v : Sample) => pack Curve {answer => (tensorAt [Sample]) v}
def values : Curve := table (tensor [Sample] {fx [F] -4, fx [F] 1, fx [F] 5})
def slopes : Curve := table (tensor [Sample] {fx [F] -2, fx [F] 3, fx [F] 6})
def read : F -> F := (fxLookupD [Curve] -4 4) values slopes
def V : Type := Tensor [7] F
def query : V -> Axis [7] -> F := fun (v : V) => fun (i : Axis [7]) => read ((tensorAt [V]) v i)
def f : V -> V := fun (v : V) => tensor [V] {query v (coord [7] 0), query v (coord [7] 1), query v (coord [7] 2), query v (coord [7] 3), query v (coord [7] 4), query v (coord [7] 5), query v (coord [7] 6)}
def samples : V := tensor [V] {fx [F] -5, fx [F] -4, fx [F] -1, fx [F] 0, fx [F] 3, fx [F] 4, fx [F] 5}
def seeds : V := tensor [V] {fx [F] 4, fx [F] 4, fx [F] 4, fx [F] -8, fx [F] 4, fx [F] 4, fx [F] 4}
def pull : V := (grad [V] f) samples seeds
def Readings : Type := quot (cocell {forward : V, reverse : V}) by Depth 1
def test boundaries : Path Readings (pack Readings {forward => f samples, reverse => pull}) (pack Readings {forward => tensor [V] {fx [F] -4, fx [F] -4, fx [F] -4, fx [F] 1, fx [F] 1, fx [F] 5, fx [F] 5}, reverse => tensor [V] {fx [F] 0, fx [F] -2, fx [F] -2, fx [F] -6, fx [F] 3, fx [F] 6, fx [F] 0}}) := refl
