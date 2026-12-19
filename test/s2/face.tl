def bad : (A : Type) -> (a : A) -> I -> A := fun (A : Type) => fun (a : A) => fun (i : I) => -- a variable is not an endpoint
hcomp A {i = i => fun (k : I) => a} a
