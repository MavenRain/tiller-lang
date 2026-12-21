-- Transport acts on both ordinary legs. Their shared value is transported once as a boundary.
def L : Tw [2] := left [i0]
def M : Tw [2] := right [i1]
def R : Tw [2] := right [i0]
def there : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> (x : A) -> (y : A) -> TwPath [A] x y -> TwPath [B] ((forward [e]) x) ((forward [e]) y) := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (x : A) => fun (y : A) => fun (p : TwPath [A] x y) => transport (fun (i : I) => TwPath [(ua [e]) i] (transport (fun (j : I) => (ua [e]) (meet i j)) x) (transport (fun (j : I) => (ua [e]) (meet i j)) y)) p
def test shared : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> (x : A) -> (y : A) -> (p : TwPath [A] x y) -> Path B (there A B e x y p M) ((forward [e]) (p M)) := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (x : A) => fun (y : A) => fun (p : TwPath [A] x y) => refl
def box : (A : Type) -> (x : A) -> (y : A) -> I -> (I -> TwPath [A] x y) -> TwPath [A] x y := fun (A : Type) => fun (x : A) => fun (y : A) => fun (i : I) => fun (u : I -> TwPath [A] x y) => hcomp (TwPath [A] x y) {i = i1 => u} (u i0)
def test side : (A : Type) -> (x : A) -> (y : A) -> (u : I -> TwPath [A] x y) -> Path (TwPath [A] x y) (box A x y i1 u) (u i1) := fun (A : Type) => fun (x : A) => fun (y : A) => fun (u : I -> TwPath [A] x y) => refl
def peak : (A : Type) -> (x : A) -> (y : A) -> (i : I) -> (u : I -> TwPath [A] x y) -> Path A (box A x y i u M) (hcomp A {i = i1 => fun (j : I) => u j M} (u i0 M)) := fun (A : Type) => fun (x : A) => fun (y : A) => fun (i : I) => fun (u : I -> TwPath [A] x y) => refl
def through : (A : Type) -> (x : A) -> (y : A) -> (p : Path A x y) -> TwPath [A] x y := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : Path A x y) => twist [y] p refl
def recover : (A : Type) -> (x : A) -> (y : A) -> (p : Path A x y) -> Path (Path A x y) (fun (i : I) => (swap [through A x y p]) (right [i])) p := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : Path A x y) => refl
