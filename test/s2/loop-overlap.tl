def bad : (A : Type) -> (a : A) -> Path A a a -> I -> A := fun (A : Type) => fun (a : A) => fun (p : Path A a a) => fun (i : I) => -- both end at a too
hcomp A {i = i0 => fun (k : I) => a, -- the middle matters
i = i0 => fun (k : I) => p k} a
