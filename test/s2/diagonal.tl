-- A face introduced at a variable must specialize through the same argument twice.
def side : (A : Type) -> (I -> A) -> I -> I -> A := fun (A : Type) => fun (u : I -> A) => fun (i : I) => fun (j : I) => hcomp A {i = i1 => fun (k : I) => u (meet j k)} (u i0)
def diagonal : (A : Type) -> (u : I -> A) -> (i : I) -> Path A (side A u i i) (side A u i i1) := fun (A : Type) => fun (u : I -> A) => fun (i : I) => refl
def applied : (A : Type) -> (u : I -> A) -> (f : I -> I) -> Path A (side A u (f i0) (f i0)) (side A u (f i0) i1) := fun (A : Type) => fun (u : I -> A) => fun (f : I -> I) => refl
