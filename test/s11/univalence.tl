-- Both maps and the two computations are uniform in the equivalence.
def identify : (A : Type) -> (B : Type) -> Equiv [A, B] -> Path Type A B := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => ua [e]
def push : (A : Type) -> (B : Type) -> Equiv [A, B] -> A -> B := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (x : A) => transport (identify A B e) x
def test beta : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> Path (A -> B) (push A B e) (forward [e]) := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => refl
def recover : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> (x : A) -> Path A ((inverse [e]) (push A B e x)) x := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (x : A) => (section [e]) x
def onto : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> (y : B) -> Path B (push A B e ((inverse [e]) y)) y := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (y : B) => (retract [e]) y
def test decode : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> Path (Equiv [A, B]) (pathEquiv [ua [e]]) e := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => refl
def proof encode : (A : Type) -> (B : Type) -> (p : Path Type A B) -> Path (Path Type A B) p (ua [pathEquiv [p]]) := fun (A : Type) => fun (B : Type) => fun (p : Path Type A B) => fun (j : I) => fun (i : I) => Glue [B] {j = i0 => pathEquiv [fun (k : I) => p (join i k)], i = i0 => pathEquiv [p], i = i1 => idEquiv [B]}
def neutral : (F : I -> Type) -> (x : F i0) -> Path (F i1) ((forward [pathEquiv [F]]) x) (transport F x) := fun (F : I -> Type) => fun (x : F i0) => refl
def line : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> (x : A) -> PathP (ua [e]) x ((forward [e]) x) := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (x : A) => fun (i : I) => glue [B] {i = i0 => e : x, i = i1 => idEquiv [B] : (forward [e]) x} ((forward [e]) x)
def identity : (A : Type) -> Equiv [A, A] := fun (A : Type) => equiv [A, A] (fun (x : A) => x) (fun (x : A) => x) (fun (x : A) => refl) (fun (x : A) => refl) (fun (x : A) => refl)
def identityLaw : (A : Type) -> Path (Equiv [A, A]) (identity A) (idEquiv [A]) := fun (A : Type) => refl
def twisted : (A : Type) -> (B : Type) -> Equiv [A, B] -> TwPath [Type] A B := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => twist [B] (ua [e]) refl
def test backwards : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> (y : B) -> Path A (transport (swap [twisted A B e]) y) ((inverse [e]) y) := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (y : B) => refl
def high : Path Type1 Type Type := ua [idEquiv [Type]]
def highBeta : (A : Type) -> Path Type (transport high A) A := fun (A : Type) => refl
def top : Path Type255 Type254 Type254 := ua [idEquiv [Type254]]
