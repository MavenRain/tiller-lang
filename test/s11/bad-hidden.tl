def bad : (A : Type) -> I -> Type := fun (A : Type) => fun (i : I) => Glue [A] {i0 = i0 => idEquiv [A], i = i1 => idEquiv [Type]}
