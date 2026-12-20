-- The same left node meets an equal expression, then a different one.
def S : Type := Fx [16, 11]
def Three : Type := Tensor [3] S
def twice : S -> S := fun (x : S) => (fxAdd [S]) x x
def repeat : S -> Three := fun (x : S) => tensor [Three] {x, x, x}
def test different : (x : S) -> (y : S) -> Path Three (repeat (twice x)) (tensor [Three] {twice x, twice y, twice x}) := fun (x : S) => fun (y : S) => refl
