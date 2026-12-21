def fam : (A : Type) -> TwPath [Type] A A := fun (A : Type) => twist [A] (ua [idEquiv [A]]) refl
def bad : (A : Type) -> (x : A) -> TwPathP [fam A] x x := fun (A : Type) => fun (x : A) => refl
