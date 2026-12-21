-- This equivalence has a section which actually varies with the dimension.
def lineEval : (A : Type) -> Equiv [I -> A, A] := fun (A : Type) => equiv [I -> A, A] (fun (u : I -> A) => u i0) (fun (x : A) => fun (i : I) => x) (fun (u : I -> A) => fun (i : I) => fun (j : I) => u (meet i j)) (fun (x : A) => refl) (fun (u : I -> A) => refl)
def test eval : (A : Type) -> (u : I -> A) -> Path A (transport (ua [lineEval A]) u) (u i0) := fun (A : Type) => fun (u : I -> A) => refl
def square : (A : Type) -> (u : I -> A) -> (i : I) -> (j : I) -> Path A ((section [lineEval A]) u i j) (u (meet i j)) := fun (A : Type) => fun (u : I -> A) => fun (i : I) => fun (j : I) => refl
def triangle : (A : Type) -> (u : I -> A) -> (i : I) -> (j : I) -> Path A ((coherence [lineEval A]) u i j) (u i0) := fun (A : Type) => fun (u : I -> A) => fun (i : I) => fun (j : I) => refl
def Corner : (A : Type) -> I -> I -> I -> Type := fun (A : Type) => fun (i : I) => fun (j : I) => fun (k : I) => Glue [A] {j = i0 => lineEval A, i = i1 & k = i1 => lineEval A}
def extend : (A : Type) -> (j : I) -> (k : I) -> Corner A i0 j k -> Corner A i1 j k := fun (A : Type) => fun (j : I) => fun (k : I) => fun (v : Corner A i0 j k) => transport (fun (i : I) => Corner A i j k) v
def test prescribed : (A : Type) -> (k : I) -> (u : I -> A) -> Path (I -> A) (extend A i0 k u) u := fun (A : Type) => fun (k : I) => fun (u : I -> A) => refl
def test newlyCovered : (A : Type) -> (x : A) -> Path (I -> A) (extend A i1 i1 x) (fun (i : I) => x) := fun (A : Type) => fun (x : A) => refl
def test outside : (A : Type) -> (x : A) -> Path A (extend A i1 i0 x) x := fun (A : Type) => fun (x : A) => refl
def atCorner : (A : Type) -> (j : I) -> (k : I) -> Corner A i1 j k -> A := fun (A : Type) => fun (j : I) => fun (k : I) => fun (v : Corner A i1 j k) => unglue [A] {k = i1 => lineEval A, j = i0 => lineEval A} v
def test image : (A : Type) -> (k : I) -> (u : I -> A) -> Path A (atCorner A i0 k (extend A i0 k u)) (u i0) := fun (A : Type) => fun (k : I) => fun (u : I -> A) => refl
def onNewFace : (A : Type) -> (j : I) -> Corner A i0 j i1 -> I -> A := fun (A : Type) => fun (j : I) => fun (v : Corner A i0 j i1) => extend A j i1 v
def test overlap : (A : Type) -> (u : I -> A) -> Path (I -> A) (onNewFace A i0 u) u := fun (A : Type) => fun (u : I -> A) => refl
def Corner2 : (A : Type) -> (B : Type) -> Equiv [A, B] -> I -> I -> I -> Type := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (i : I) => fun (j : I) => fun (k : I) => Glue [B] {j = i0 => e, i = i1 & k = i1 => e}
def extend2 : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> (j : I) -> (k : I) -> Corner2 A B e i0 j k -> Corner2 A B e i1 j k := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (j : I) => fun (k : I) => fun (v : Corner2 A B e i0 j k) => transport (fun (i : I) => Corner2 A B e i j k) v
def baseImage2 : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> (j : I) -> (k : I) -> Corner2 A B e i0 j k -> B := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (j : I) => fun (k : I) => fun (v : Corner2 A B e i0 j k) => unglue [B] {k = i1 => e, j = i0 => e} (extend2 A B e j k v)
def test baseAgree2 : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> (j : I) -> (v : Corner2 A B e i0 j i1) -> Path B (baseImage2 A B e j i1 v) ((forward [e]) (extend2 A B e j i1 v)) := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (j : I) => fun (v : Corner2 A B e i0 j i1) => refl
