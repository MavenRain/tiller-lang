-- Endpoints are the two sources. The common target is a single point.
def L : Tw [2] := left [i0]
def M : Tw [2] := left [i1]
def R : Tw [2] := right [i0]
def test middle : Path (Tw [2]) (right [i1]) M := refl
def identity : TwPath [Tw [2]] L R := twist [M] (fun (i : I) => left [i]) (fun (i : I) => right [i])
def reverse : TwPath [Tw [2]] R L := fun (s : Tw [2]) => swap [s]
def endSwap : Path (TwPath [Tw [2]] R L) (swap [identity]) reverse := refl
def fixed : Path (Tw [2]) (swap [M]) M := refl
def twice : (s : Tw [2]) -> Path (Tw [2]) (swap [swap [s]]) s := fun (s : Tw [2]) => refl
def asymmetric : TwPath [I] i0 i1 := twist [i1] (fun (i : I) => i) (fun (i : I) => i1)
def flipped : TwPath [I] i1 i0 := swap [asymmetric]
def test leg : Path (Path I i0 i1) (fun (i : I) => flipped (right [i])) (fun (i : I) => i) := refl
def test otherLeg : (i : I) -> Path I (flipped (left [i])) i1 := fun (i : I) => refl
def peak : Path I (flipped M) i1 := refl
def legs : (A : Type) -> (x : A) -> (y : A) -> (p : TwPath [A] x y) -> TwPath [A] x y := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : TwPath [A] x y) => twist [p M] (fun (i : I) => p (left [i])) (fun (i : I) => p (right [i]))
def eta : (A : Type) -> (x : A) -> (y : A) -> (p : TwPath [A] x y) -> Path (TwPath [A] x y) (legs A x y p) p := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : TwPath [A] x y) => refl
def involution : (A : Type) -> (x : A) -> (y : A) -> (p : TwPath [A] x y) -> Path (TwPath [A] x y) (swap [swap [p]]) p := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : TwPath [A] x y) => refl
def lift : (F : Tw [2] -> Type) -> (v : (w : Tw [2]) -> F w) -> TwPathP [F] (v L) (v R) := fun (F : Tw [2] -> Type) => fun (v : (w : Tw [2]) -> F w) => twist [v M] (fun (j : I) => v (left [j])) (fun (j : I) => v (right [j]))
def test ordinary : (F : Tw [2] -> Type) -> (v : (w : Tw [2]) -> F w) -> PathP (fun (i : I) => F (right [i])) (v R) (v M) := fun (F : Tw [2] -> Type) => fun (v : (w : Tw [2]) -> F w) => fun (i : I) => (swap [lift F v]) (left [i])
def rev : (A : Type) -> (x : A) -> (y : A) -> TwPath [A] x y -> TwPath [A] y x := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : TwPath [A] x y) => fun (s : Tw [2]) => p (swap [s])
def test swapCong : (A : Type) -> (x : A) -> (y : A) -> (p : TwPath [A] x y) -> Path (TwPath [A] x y) (swap [swap [p]]) (swap [rev A x y p]) := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : TwPath [A] x y) => refl
def mk : (A : Type) -> (x : A) -> (y : A) -> TwPath [A] y x -> TwPath [A] x y := fun (A : Type) => fun (x : A) => fun (y : A) => fun (q : TwPath [A] y x) => twist [q M] (fun (i : I) => q (right [i])) (fun (i : I) => q (left [i]))
def test swapTrans : (A : Type) -> (x : A) -> (y : A) -> (q : TwPath [A] y x) -> Path (TwPath [A] y x) (swap [mk A x y q]) q := fun (A : Type) => fun (x : A) => fun (y : A) => fun (q : TwPath [A] y x) => refl
def Twist : Type := quot (cell {Tw, left, swap, ua, glue, equiv}) by Tags
def swap : Twist := make Twist swap
def test contextual : Path Twist swap (make Twist swap) := refl
