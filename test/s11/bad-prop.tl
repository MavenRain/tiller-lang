def bad : (A : Type) -> (h : isProp [A]) -> (x : A) -> (y : A) -> Path A x y := fun (A : Type) => fun (h : isProp [A]) => fun (x : A) => fun (y : A) => refl
