def bad : (A : Type) -> A -> Type := fun (A : Type) => fun (x : A) => Trunc [A, x]
