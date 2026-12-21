def loop : (A : Type) -> (x : A) -> Path A x x := fun (A : Type) => fun (x : A) => refl
def Tri : (A : Type) -> Type := fun (A : Type) => (x : A) -> Path (Path A x x) (loop A x) (loop A x)
def withProof : (A : Type) -> Tri A -> Equiv [A, A] := fun (A : Type) => fun (c : Tri A) => equiv [A, A] (fun (x : A) => x) (fun (x : A) => x) (loop A) (loop A) c
def bad : (A : Type) -> (c : Tri A) -> (d : Tri A) -> Path (Equiv [A, A]) (withProof A c) (withProof A d) := fun (A : Type) => fun (c : Tri A) => fun (d : Tri A) => refl
