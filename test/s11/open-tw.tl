-- Whole-leg equality must remain true after application to an opaque point.
def L : Tw [2] := left [i0]
def M : Tw [2] := left [i1]
def R : Tw [2] := right [i0]
def diagonal : TwPath [Tw [2]] L R := twist [M] (fun (i : I) => left [i]) (fun (i : I) => right [i])
def test point : (s : Tw [2]) -> Path (Tw [2]) (diagonal s) s := fun (s : Tw [2]) => refl
def test rigid : (d : I -> Tw [2]) -> (i : I) -> Path (Tw [2]) ((swap [diagonal]) (d i)) (swap [d i]) := fun (d : I -> Tw [2]) => fun (i : I) => refl
def test folded : (A : Type) -> (f : Tw [2] -> A) -> (s : Tw [2]) -> Path A (f (diagonal (swap [s]))) (f (swap [s])) := fun (A : Type) => fun (f : Tw [2] -> A) => fun (s : Tw [2]) => refl
def onto : (A : Type) -> (s : Tw [2]) -> ((u : Tw [2]) -> A) -> A := fun (A : Type) => fun (s : Tw [2]) => fun (f : Tw [2] -> A) => (fun (p : TwPath [A] (f L) (f R)) => p s) (twist [f M] (fun (i : I) => f (left [i])) (fun (i : I) => f (right [i])))
def generic : (A : Type) -> (s : Tw [2]) -> (f : Tw [2] -> A) -> Path A (onto A s f) (f s) := fun (A : Type) => fun (s : Tw [2]) => fun (f : Tw [2] -> A) => refl
