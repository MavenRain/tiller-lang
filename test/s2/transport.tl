-- A path in a universe is also an interval-indexed family.
def move : (F : I -> Type) -> F i0 -> F i1 := fun (F : I -> Type) => fun (x : F i0) => transport F x
def constant : (A : Type) -> Path (A -> A) (move (fun (j : I) => A)) (fun (x : A) => x) := fun (A : Type) => refl
def line : (A : Type) -> Path Type A A := fun (A : Type) => refl
def along : (A : Type) -> (x : A) -> Path A (transport (line A) x) x := fun (A : Type) => fun (x : A) => refl
def varying : (A : Type) -> (B : Type) -> (p : Path Type A B) -> A -> B := fun (A : Type) => fun (B : Type) => fun (p : Path Type A B) => fun (x : A) => transport p x
def pointwise : (D : Type) -> (F : I -> Type) -> (f : D -> F i0) -> Path (D -> F i1) (transport (fun (i : I) => D -> F i) f) (fun (d : D) => move F (f d)) := fun (D : Type) => fun (F : I -> Type) => fun (f : D -> F i0) => refl
def lift : (F : I -> Type) -> (x : F i0) -> PathP F x (move F x) := fun (F : I -> Type) => fun (x : F i0) => fun (i : I) => transport (fun (j : I) => F (meet i j)) x
def pathMove : (A : Type) -> (u : I -> A) -> (v : I -> A) -> (p : Path A (u i0) (v i0)) -> Path (Path A (u i1) (v i1)) (transport (fun (i : I) => Path A (u i) (v i)) p) (fun (j : I) => hcomp A {j = i0 => u, j = i1 => v} (p j)) := fun (A : Type) => fun (u : I -> A) => fun (v : I -> A) => fun (p : Path A (u i0) (v i0)) => refl
