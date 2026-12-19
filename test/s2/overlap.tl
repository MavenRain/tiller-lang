def bad : (A : Type) -> (a : A) -> (b : A) -> Path A a b -> I -> I -> A := fun (A : Type) => fun (a : A) => fun (b : A) => fun (p : Path A a b) => fun (i : I) => fun (j : I) => -- both tubes start at a
hcomp A {i = i0 => fun (k : I) => a, -- disagree at the intersection
j = i1 => fun (k : I) => p k} a
