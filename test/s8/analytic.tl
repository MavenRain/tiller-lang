def F : Type := Fx [16, 8]
def V : Type := Tensor [2] F
def Y : Type := Tensor [2, 2] F
def at : V -> Axis [2] -> F := tensorAt [V]
def x : V -> F := fun (v : V) => at v (coord [2] 0)
def y : V -> F := fun (v : V) => at v (coord [2] 1)
def mul : F -> F -> F := fxMul [F]
def lift : F -> F -> F -> Y := fun (a : F) => fun (b : F) => fun (p : F) => tensor [Y] {p, (fxAdd [F]) p (mul a a), (fxSub [F]) ((fxDiv [F] -2) b) a, (fxNeg [F]) b}
def f : V -> Y := fun (v : V) => lift (x v) (y v) (mul (x v) (y v))
def input : V := tensor [V] {fx [F] 384, fx [F] -128}
def seed : Y := tensor [Y] {fx [F] 512, fx [F] -256, fx [F] 128, fx [F] -512}
def reverse : V -> Y -> V := grad [V] f
def result : V := reverse input seed
def Observation : Type := quot (cocell {value : Y, pull : V}) by Depth 1
def test polynomial : Path Observation (pack Observation {value => f input, pull => result}) (pack Observation {value => tensor [Y] {fx [F] -192, fx [F] 384, fx [F] -320, fx [F] 128}, pull => tensor [V] {fx [F] -1024, fx [F] 832}}) := refl
def identity : V -> V := fun (v : V) => v
def proof passthrough : (v : V) -> (s : V) -> Path V ((grad [V] identity) v s) s := fun (v : V) => fun (s : V) => refl
def constant : V -> Y := fun (v : V) => seed
def proof independent : (v : V) -> (s : Y) -> Path V ((grad [V] constant) v s) (tensor [V] {fx [F] 0, fx [F] 0}) := fun (v : V) => fun (s : Y) => refl
