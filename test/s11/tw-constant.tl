-- A constant pair of types has the same head as the constant lambda.
def alias : (A : Type) -> TwPath [Type] (A -> A) (A -> A) := fun (A : Type) => twist [A -> A] refl refl
def use : (A : Type) -> (s : Tw [2]) -> alias A s -> A -> A := fun (A : Type) => fun (s : Tw [2]) => fun (f : alias A s) => fun (x : A) => f x
def test same : (A : Type) -> (s : Tw [2]) -> (f : A -> A) -> Path (A -> A) (use A s f) f := fun (A : Type) => fun (s : Tw [2]) => fun (f : A -> A) => refl
def innerI : TwPath [I] i0 i0 := twist [i0] (fun (i : I) => i0) (fun (i : I) => i0)
def outerI : TwPath [TwPath [I] i0 i0] innerI innerI := twist [innerI] (fun (i : I) => innerI) (fun (i : I) => innerI)
def test multiDim : (A : Type) -> (a : A) -> (s1 : Tw [2]) -> (s2 : Tw [2]) -> Path A (hcomp A {(outerI s1 s2) = i0 => fun (j : I) => a} a) a := fun (A : Type) => fun (a : A) => fun (s1 : Tw [2]) => fun (s2 : Tw [2]) => refl
def midAlias : (A : Type) -> TwPath [TwPath [Type] (A -> A) (A -> A)] (alias A) (alias A) := fun (A : Type) => twist [alias A] refl refl
def outerAlias : (A : Type) -> TwPath [TwPath [TwPath [Type] (A -> A) (A -> A)] (alias A) (alias A)] (midAlias A) (midAlias A) := fun (A : Type) => twist [midAlias A] refl refl
def multiType : (A : Type) -> (s1 : Tw [2]) -> (s2 : Tw [2]) -> (s3 : Tw [2]) -> outerAlias A s1 s2 s3 := fun (A : Type) => fun (s1 : Tw [2]) => fun (s2 : Tw [2]) => fun (s3 : Tw [2]) => fun (x : A) => x
def ufam : TwPath [Type1] Type Type := twist [Type] refl refl
def twFamTr : (A : Type) -> (B : Type) -> TwPathP [ufam] A B -> A -> B := fun (A : Type) => fun (B : Type) => fun (p : TwPathP [ufam] A B) => fun (a : A) => transport p a
def Bool : Type := quot (cell {f, t}) by Tags
def not : Bool -> Bool := fold Bool Bool {f => make Bool t, t => make Bool f}
def twFn : (A : Type) -> (f : A -> Bool) -> TwPath [A -> Bool] f f := fun (A : Type) => fun (f : A -> Bool) => twist [f] refl refl
def test finiteCrossKind : (A : Type) -> (f : A -> Bool) -> (s : Tw [2]) -> (x : A) -> Path Bool (not (not (twFn A f s x))) (f x) := fun (A : Type) => fun (f : A -> Bool) => fun (s : Tw [2]) => fun (x : A) => refl
def twLegsI : TwPath [I] i0 i0 -> TwPath [I] i0 i0 := fun (p : TwPath [I] i0 i0) => twist [p (left [i1])] (fun (i : I) => p (left [i])) (fun (i : I) => p (right [i]))
def faceUse : (A : Type) -> (t : I -> I -> A) -> I -> I -> A := fun (A : Type) => fun (t : I -> I -> A) => fun (d : I) => fun (e : I) => hcomp A {d = i0 => fun (j : I) => t e j} (t e i0)
def test faceCrossKind : (A : Type) -> (t : I -> I -> A) -> (p : TwPath [I] i0 i0) -> (s : Tw [2]) -> Path A (faceUse A t (p s) (p s)) (faceUse A t (p s) (twLegsI p s)) := fun (A : Type) => fun (t : I -> I -> A) => fun (p : TwPath [I] i0 i0) => fun (s : Tw [2]) => refl
