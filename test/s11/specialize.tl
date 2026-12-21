-- A suspended box can become stationary, empty or total under substitution.
def cap : (I -> Type) -> I -> Type := fun (p : I -> Type) => fun (j : I) => hcomp Type {j = i0 => p} (p i0)
def test still : (A : Type) -> (j : I) -> Path Type (cap (fun (i : I) => A) j) A := fun (A : Type) => fun (j : I) => refl
def test end : (p : I -> Type) -> Path Type (cap p i0) (p i1) := fun (p : I -> Type) => refl
def test start : (p : I -> Type) -> Path Type (cap p i1) (p i0) := fun (p : I -> Type) => refl
def descend : (p : I -> Type) -> p i0 -> p i1 := fun (p : I -> Type) => fun (v : p i0) => transport (fun (i : I) => hcomp Type {i = i1 => p} (p i0)) v
def test forward : (p : I -> Type) -> (v : p i0) -> Path (p i1) (descend p v) (transport p v) := fun (p : I -> Type) => fun (v : p i0) => refl
def test dependent : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> Path (A -> B) (descend (fun (i : I) => (ua [e]) i)) (forward [e]) := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => refl
def chart : (A : Type) -> (B : Type) -> Equiv [A, B] -> I -> Type := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (i : I) => Glue [B] {i = i0 => e}
def opaque : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> (f : I -> I) -> chart A B e (f i0) -> chart A B e (f i1) := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (f : I -> I) => fun (x : chart A B e (f i0)) => transport (fun (i : I) => chart A B e (f i)) x
def test expose : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> Path (A -> B) (opaque A B e (fun (i : I) => i)) (forward [e]) := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => refl
def test const : (A : Type) -> (B : Type) -> (e : Equiv [A, B]) -> (j : I) -> Path (chart A B e j -> chart A B e j) (opaque A B e (fun (i : I) => j)) (fun (v : chart A B e j) => v) := fun (A : Type) => fun (B : Type) => fun (e : Equiv [A, B]) => fun (j : I) => refl
