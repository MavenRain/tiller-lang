-- Restricting f i0 gives no information about f i1.
def side : (A : Type) -> (I -> A) -> I -> I -> A := fun (A : Type) => fun (u : I -> A) => fun (i : I) => fun (j : I) => hcomp A {i = i1 => fun (k : I) => u (meet j k)} (u i0)
def bad : (A : Type) -> (u : I -> A) -> (f : I -> I) -> Path A (side A u (f i0) (f i1)) (side A u (f i0) i1) := fun (A : Type) => fun (u : I -> A) => fun (f : I -> I) => -- arguments differ
refl
