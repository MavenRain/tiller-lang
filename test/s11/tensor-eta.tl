def V : Type := Tensor [2, 2] (Fx [7, 3])
def at : V -> Axis [2] -> Axis [2] -> Fx [7, 3] := tensorAt [V]
def rebuild : V -> V := fun (v : V) => tensor [V] {at v (coord [2] 0) (coord [2] 0), at v (coord [2] 1) (coord [2] 0), at v (coord [2] 0) (coord [2] 1), at v (coord [2] 1) (coord [2] 1)}
def test all : (v : V) -> Path V (rebuild v) v := fun (v : V) => refl
def neutral : (A : Type) -> (f : A -> V) -> (x : A) -> Path V (f x) (rebuild (f x)) := fun (A : Type) => fun (f : A -> V) => fun (x : A) => refl
