def F : Type := Fx [16, 11]
def V : Type := Tensor [2] F
def z : F := fx [F] 0
def mul : F -> F -> F := fxMul [F]
def test zero : (g : F) -> Path V (tensor [V] {mul z g, mul g z}) (tensor [V] {z, z}) := fun (g : F) => refl
