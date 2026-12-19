def bad : (A : Type) -> A -> A -> I -> A := fun (A : Type) => fun (a : A) => fun (b : A) => fun (i : I) => -- the base is a
hcomp A {i = i0 => fun (k : I) => b} a
