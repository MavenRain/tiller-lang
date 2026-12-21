def bad : (A : Type) -> (x : A) -> PathP (ua [idEquiv [A]]) x x := fun (A : Type) => fun (x : A) => refl
