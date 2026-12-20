def F : Type := Fx [16, 8]
def V : Type := Tensor [2] F
def Loss : Type := Tensor [1] F
def item : F -> Loss := fun (x : F) => tensor [Loss] {x}
def pair : F -> F -> V := fun (x : F) => fun (y : F) => tensor [V] {x, y}
def at : V -> Axis [2] -> F := tensorAt [V]
def times : F -> F -> F := fxMul [F]
def objective : F -> F -> F := fun (x : F) => fun (y : F) => (fxSub [F]) ((fxAdd [F]) (times x y) ((fxDiv [F] 2) (times x x))) ((fxDiv [F] 3) y)
def cost : V -> Loss := fun (v : V) => item (objective (at v (coord [2] 0)) (at v (coord [2] 1)))
def x : F := fx [F] 57
def y : F := fx [F] -311
def atPoint : Loss := cost (pair x y)
def derivative : V := (grad [V] cost) (pair x y) (item (fx [F] 179))
def aroundX : V := pair (objective (fx [F] 25) y) (objective (fx [F] 89) y)
def aroundY : V := pair (objective x (fx [F] -343)) (objective x (fx [F] -279))
def Reading : Type := quot (cocell {loss : Loss, gradient : V}) by Depth 1
def test nonIntegral : Path Reading (pack Reading {loss => atPoint, gradient => derivative}) (pack Reading {loss => item (fx [F] 41), gradient => pair (fx [F] -177) (fx [F] -20)}) := refl
