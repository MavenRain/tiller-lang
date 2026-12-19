-- Finite tubes. A is abstract, so a result cannot be guessed from its type.
def empty : (A : Type) -> (a : A) -> Path A (hcomp A {} a) a := fun (A : Type) => fun (a : A) => refl
def full : (A : Type) -> (u : I -> A) -> Path A (hcomp A {i0 = i0 => u} (u i0)) (u i1) := fun (A : Type) => fun (u : I -> A) => refl
def fill : (A : Type) -> (u : I -> A) -> I -> A := fun (A : Type) => fun (u : I -> A) => fun (i : I) => hcomp A {i = i1 => u} (u i0)
def sides : (A : Type) -> (u : I -> A) -> Path A (u i0) (u i1) := fun (A : Type) => fun (u : I -> A) => fun (i : I) => fill A u i
def agree : (A : Type) -> (u : I -> I -> A) -> (i : I) -> (j : I) -> A := fun (A : Type) => fun (u : I -> I -> A) => fun (i : I) => fun (j : I) => hcomp A {i = i0 => fun (k : I) => u j k, j = i0 => fun (k : I) => u i k} (u (join i j) i0)
def overlap : (A : Type) -> (u : I -> I -> A) -> (j : I) -> Path A (agree A u i0 j) (u j i1) := fun (A : Type) => fun (u : I -> I -> A) => fun (j : I) => refl
def faceType : (F : I -> Type) -> (s : (i : I) -> F i) -> (i : I) -> F i := fun (F : I -> Type) => fun (s : (i : I) -> F i) => fun (i : I) => hcomp (F i) {i = i0 => fun (k : I) => s i0} (s i)
def split : (A : Type) -> (u : I -> A) -> (i : I) -> (j : I) -> Path A (fill A u (join i j)) (hcomp A {j = i1 => u, i = i1 => u} (u i0)) := fun (A : Type) => fun (u : I -> A) => fun (i : I) => fun (j : I) => refl
def intersect : (A : Type) -> (u : I -> A) -> (i : I) -> (j : I) -> Path A (fill A u (meet i j)) (hcomp A {i = i1 & j = i1 => u} (u i0)) := fun (A : Type) => fun (u : I -> A) => fun (i : I) => fun (j : I) => refl
