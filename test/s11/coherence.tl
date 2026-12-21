def loop : (A : Type) -> (x : A) -> Path A x x := fun (A : Type) => fun (x : A) => refl
def Tri : (A : Type) -> Type := fun (A : Type) => (x : A) -> Path (Path A x x) (loop A x) (loop A x)
def withProof : (A : Type) -> Tri A -> Equiv [A, A] := fun (A : Type) => fun (c : Tri A) => equiv [A, A] (fun (x : A) => x) (fun (x : A) => x) (loop A) (loop A) c
-- Let only the last field vary and compare all of it, including its interior.
def box : (A : Type) -> I -> (I -> Tri A) -> Equiv [A, A] := fun (A : Type) => fun (j : I) => fun (h : I -> Tri A) => hcomp (Equiv [A, A]) {j = i0 => fun (i : I) => withProof A (h i)} (withProof A (h i0))
def test top : (A : Type) -> (j : I) -> (h : I -> Tri A) -> Path (Tri A) (coherence [box A j h]) (hcomp (Tri A) {j = i0 => h} (h i0)) := fun (A : Type) => fun (j : I) => fun (h : I -> Tri A) => refl
def test recover : (A : Type) -> (c : Tri A) -> Path (Tri A) (coherence [pathEquiv [ua [withProof A c]]]) c := fun (A : Type) => fun (c : Tri A) => refl
def test inverseBox : (A : Type) -> (B : Type) -> (h : I -> Equiv [A, B]) -> (j : I) -> Path (B -> A) (inverse [hcomp (Equiv [A, B]) {j = i1 => h} (h i0)]) (hcomp (B -> A) {j = i1 => fun (i : I) => inverse [h i]} (inverse [h i0])) := fun (A : Type) => fun (B : Type) => fun (h : I -> Equiv [A, B]) => fun (j : I) => refl
