def bad : (A : Type) -> I -> A -> A := fun (A : Type) => fun (i : I) => fun (x : A) => glue [A] {i = i0 & i = i1 => idEquiv [A] : missing} x
