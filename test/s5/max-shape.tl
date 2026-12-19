def F : Type := Fx [16, 0]
def Whole : Type := Axis [1024]
def last : Whole := coord [1024] 1023
def Vector : Type := Tensor [1024] F
def final : Vector -> F := fun (v : Vector) => (tensorAt [Vector]) v last
def direct : (v : Vector) -> Path F (final v) ((tensorAt [Vector]) v (coord [1024] 1023)) := fun (v : Vector) => refl
def bounded : F -> F := fxDiv [F] -32768
def extreme : Path F (bounded (fx [F] -32768)) (fx [F] 1) := refl
