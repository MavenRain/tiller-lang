def F : Type := Fx [4, 1]
def V : Type := Tensor [2] F
def pair : F -> F -> V := fun (p : F) => fun (q : F) => tensor [V] {p, q}
def x : V -> F := fun (v : V) => (tensorAt [V]) v (coord [2] 0)
def y : V -> F := fun (v : V) => (tensorAt [V]) v (coord [2] 1)
def both : F -> V := fun (p : F) => pair p p
def h : F -> F := fxDiv [F] 2
def shared : V -> V := fun (v : V) => both (h (x v))
def repeated : V -> V := fun (v : V) => pair (h (x v)) (h (x v))
def tiny : V := both (fx [F] 1)
def joined : V := pair (fx [F] 1) (fx [F] 0)
def diagonal : V -> V := fun (v : V) => pair (h ((fxMax [F]) (x v) (x v))) (h (x v))
def plusZero : V -> V := fun (v : V) => pair (h ((fxAdd [F]) (x v) ((fxSub [F]) (y v) (y v)))) (h (x v))
def Sharing : Type := quot (cocell {letBound : V, writtenTwice : V, maxCopy : V, offset : V}) by Depth 1
def test joinBeforeRounding : Path Sharing (pack Sharing {letBound => (grad [V] shared) tiny tiny, writtenTwice => (grad [V] repeated) tiny tiny, maxCopy => (grad [V] diagonal) tiny tiny, offset => (grad [V] plusZero) tiny tiny}) (pack Sharing {letBound => joined, writtenTwice => joined, maxCopy => joined, offset => joined}) := refl
def different : V -> V := fun (v : V) => pair (h (x v)) ((fxDiv [F] -2) (x v))
def test opposite : Path V ((grad [V] different) tiny (pair (fx [F] 3) (fx [F] 1))) (pair (fx [F] 2) (fx [F] 0)) := refl
def m : F -> F -> F := fxMax [F]
def maxima : V -> V := fun (v : V) => pair (m (x v) (y v)) (m (y v) (x v))
def seed : V := pair (fx [F] 3) (fx [F] 5)
def test leftTie : Path V ((grad [V] maxima) tiny seed) seed := refl
def test combinedClip : Path V ((grad [V] maxima) joined seed) (pair (fx [F] 7) (fx [F] 0)) := refl
def mix : V -> V := fun (v : V) => pair ((fxMul [F]) (x v) (y v)) ((fxAdd [F]) (x v) (y v))
def unit : V := both (fx [F] 2)
def test justFits : Path V ((grad [V] mix) (pair (fx [F] 5) (fx [F] 2)) unit) (pair (fx [F] 4) (fx [F] 7)) := refl
def test outside : Path V ((grad [V] mix) (pair (fx [F] 6) (fx [F] 4)) unit) (both (fx [F] 0)) := refl
def negate : V -> V := fun (v : V) => pair ((fxNeg [F]) (x v)) ((fxDiv [F] -1) (y v))
def difference : V -> V := fun (v : V) => pair ((fxSub [F]) (x v) (fx [F] 1)) ((fxMul [F]) (y v) (fx [F] 2))
def low : V := both (fx [F] -8)
def Extremes : Type := quot (cocell {negatives : V, lower : V}) by Depth 1
def test lowerBound : Path Extremes (pack Extremes {negatives => (grad [V] negate) low unit, lower => (grad [V] difference) low unit}) (pack Extremes {negatives => both (fx [F] 0), lower => pair (fx [F] 0) (fx [F] 2)}) := refl
