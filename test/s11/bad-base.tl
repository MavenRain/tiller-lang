def bad : (A : Type) -> A -> A -> A := fun (A : Type) => fun (x : A) => fun (y : A) => glue [A] {i1 = i1 => idEquiv [A] : x} y
