def bad : (A : Type) -> A -> A -> A := fun (A : Type) => fun (a : A) => fun (b : A) => -- a covering tube cannot hide a bad one
hcomp A {i1 = i1 => fun (k : I) => a, -- always true
i0 = i0 => fun (k : I) => b} a
