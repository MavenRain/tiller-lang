def bad : (A : Type) -> (a : A) -> (I -> I) -> A := fun (A : Type) => fun (a : A) => fun (f : I -> I) => -- unknown maps need not be lattice terms
hcomp A {(f i0) = i1 => fun (k : I) => a} a
