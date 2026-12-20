def F : Type := Fx [16, 11]
def V : Type := Tensor [4] F
def B : Type := quot (cell {negative, positive}) by Tags
def score : V -> F := fun (v : V) => (tensorAt [V]) v (coord [4] 2)
def compare : F -> F -> B := fxLt [F, B]
def test tied : (v : V) -> Path B (compare (score v) (score v)) (make B negative) := fun (v : V) => refl
