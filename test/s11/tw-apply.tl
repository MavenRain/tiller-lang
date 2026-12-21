-- A dimension computed by a twisted path can select a neutral endpoint.
def start : TwPath [I] i0 i0 := twist [i0] refl refl
def test ordinary : (A : Type) -> (x : A) -> (y : A) -> (p : Path A x y) -> (s : Tw [2]) -> Path A (p (start s)) x := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : Path A x y) => fun (s : Tw [2]) => refl
def outer : (A : Type) -> (x : A) -> (y : A) -> (p : TwPath [A] x y) -> (s : Tw [2]) -> Path A (p (right [start s])) y := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : TwPath [A] x y) => fun (s : Tw [2]) => refl
