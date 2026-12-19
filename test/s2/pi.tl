-- Higher universes, dependent substitution and capture avoidance
def small : Type1 := Type
def large : Type2 := (A : Type1) -> A -> A
def id : (A : Type) -> A -> A := fun (A : Type) => fun (x : A) => x
def use : (A : Type) -> (B : A -> Type) -> ((x : A) -> B x) -> (y : A) -> B (id A y) := fun (A : Type) => fun (B : A -> Type) => fun (f : (x : A) -> B x) => fun (y : A) => f y
def beta : (A : Type) -> (x : A) -> Path A ((fun (y : A) => id A y) x) x := fun (A : Type) => fun (x : A) => refl
def alpha : Path ((A : Type) -> A -> A) id (fun (X : Type) => fun (z : X) => z) := refl
def shadow : (A : Type) -> (x : A) -> Path (A -> A) ((fun (x : A) => fun (x : A) => x) x) (id A) := fun (A : Type) => fun (x : A) => refl
def capture : (A : Type) -> (y : A) -> Path (A -> A) ((fun (x : A) => fun (y : A) => x) y) (fun (z : A) => y) := fun (A : Type) => fun (y : A) => refl
def eta : (A : Type) -> (B : A -> Type) -> (f : (x : A) -> B x) -> Path ((x : A) -> B x) (fun (x : A) => f x) f := fun (A : Type) => fun (B : A -> Type) => fun (f : (x : A) -> B x) => refl
def applyId : Path ((A : Type) -> (x : A) -> A) ((fun (f : (X : Type) -> X -> X) => f) id) id := refl
