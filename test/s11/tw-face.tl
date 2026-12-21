def edge : (A : Type) -> A -> A := fun (A : Type) => fun (x : A) => hcomp A {(right [i0]) = i0 => fun (j : I) => x} x
