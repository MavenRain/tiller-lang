def bad : (A : Type) -> (B : Type) -> I -> Type := fun (A : Type) => fun (B : Type) => fun (i : I) => Glue [B] {i = i0 => idEquiv [A]}
