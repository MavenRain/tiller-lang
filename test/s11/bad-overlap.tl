def bad : (A : Type) -> Equiv [A, A] -> I -> I -> Type := fun (A : Type) => fun (e : Equiv [A, A]) => fun (i : I) => fun (j : I) => Glue [A] {i = i0 => e, j = i1 => idEquiv [A]}
