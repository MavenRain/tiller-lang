-- A dimension substitution can make a previously open chart total.
def start : TwPath [I] i0 i0 := twist [i0] refl refl
def Patch : (A : Type) -> I -> Type := fun (A : Type) => fun (i : I) => Glue [A] {i = i0 => idEquiv [A]}
def test total : (A : Type) -> (s : Tw [2]) -> Path Type (Patch A (start s)) A := fun (A : Type) => fun (s : Tw [2]) => refl
