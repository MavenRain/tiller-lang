-- Endpoints, generic evaluation, eta and a dependent path in its exact family
def endpoints : (A : Type) -> (x : A) -> (y : A) -> (p : Path A x y) -> Path (Path A (p i0) (p i1)) (fun (i : I) => p i) p := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : Path A x y) => refl
def section : (F : I -> Type) -> (s : (i : I) -> F i) -> PathP F (s i0) (s i1) := fun (F : I -> Type) => fun (s : (j : I) -> F j) => fun (i : I) => s i
def at : (F : I -> Type) -> (s : (i : I) -> F i) -> (i : I) -> Path (F i) (section F s i) (s i) := fun (F : I -> Type) => fun (s : (j : I) -> F j) => fun (i : I) => refl
def loop : (A : Type) -> (a : A) -> PathP (fun (i : I) => A) a a := fun (A : Type) => fun (a : A) => refl
def higher : (A : Type) -> (a : A) -> Path (Path A a a) (loop A a) refl := fun (A : Type) => fun (a : A) => refl
def Law : Type2 := Path Type1 ((X : Type) -> X -> X) ((Y : Type) -> Y -> Y)
def alias : Law := refl
def pass : (A : Type) -> (x : A) -> (y : A) -> Path A x y -> A := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : Path A x y) => p i1
