def constant : (A : Type) -> (x : A) -> (p : TwPath [A] x x) -> Path A (p (right [i1])) x := fun (A : Type) => fun (x : A) => fun (p : TwPath [A] x x) => refl
