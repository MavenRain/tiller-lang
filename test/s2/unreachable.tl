def bad : (A : Type) -> A -> A := fun (A : Type) => fun (a : A) => -- still check the tube
hcomp A {i1 = i0 => missing} a
