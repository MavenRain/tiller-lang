-- A proposition declaration is checked path data, never a global flag.
def local : (P : Type) -> (h : isProp [P]) -> Type := fun (P : Type) => fun (h : isProp [P]) => Trunc [P, h]
def proof irrelevant : (P : Type) -> (h : isProp [P]) -> (x : local P h) -> (y : local P h) -> Path (local P h) x y := fun (P : Type) => fun (h : isProp [P]) => fun (x : local P h) => fun (y : local P h) => squash [P, h] x y
def test actual : (P : Type) -> (h : isProp [P]) -> (x : P) -> (y : P) -> Path (Path P x y) (irrelevant P h x y) (h x y) := fun (P : Type) => fun (h : isProp [P]) => fun (x : P) => fun (y : P) => refl
def Fact : Type1 := (A : Type) -> isProp [A] -> A -> A
def only : isProp [Fact] := fun (u : Fact) => fun (v : Fact) => fun (i : I) => fun (A : Type) => fun (p : isProp [A]) => fun (a : A) => p (u A p a) (v A p a) i
def fact : Trunc [Fact, only] := fun (A : Type) => fun (p : isProp [A]) => fun (a : A) => a
def test example : (u : Fact) -> Path (Trunc [Fact, only]) fact u := fun (u : Fact) => squash [Fact, only] fact u
