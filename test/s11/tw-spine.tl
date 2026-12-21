-- The two functions vary along the left leg but agree at input zero.
def maps : TwPath [I -> I] (fun (k : I) => i0) (fun (k : I) => k) := twist [fun (k : I) => k] (fun (i : I) => fun (k : I) => meet i k) refl
def atZero : Tw [2] -> I := fun (s : Tw [2]) => maps s i0
def onBoth : (s : Tw [2]) -> Path I (atZero s) i0 := fun (s : Tw [2]) => refl
def test underPath : (s : Tw [2]) -> (p : Path I i1 i0) -> Path I (p (atZero s)) i1 := fun (s : Tw [2]) => fun (p : Path I i1 i0) => refl
def onCover : I -> Type1 := fun (j : I) => Glue [Type] {j = i0 => idEquiv [Type]}
def test hit : (s : Tw [2]) -> Path Type1 (onCover (atZero s)) Type := fun (s : Tw [2]) => refl
def lattice : (s : Tw [2]) -> (j : I) -> Path I (meet (atZero s) j) i0 := fun (s : Tw [2]) => fun (j : I) => refl
def delayed : TwPath [I -> I] (fun (k : I) => i0) (fun (k : I) => k) -> Tw [2] -> Path I i1 i0 -> I := fun (q : TwPath [I -> I] (fun (k : I) => i0) (fun (k : I) => k)) => fun (s : Tw [2]) => fun (p : Path I i1 i0) => p (q s i0)
def test specialize : (s : Tw [2]) -> (p : Path I i1 i0) -> Path I (delayed maps s p) i1 := fun (s : Tw [2]) => fun (p : Path I i1 i0) => refl
def delayedChart : TwPath [I -> I] (fun (k : I) => i0) (fun (k : I) => k) -> Tw [2] -> Type1 := fun (q : TwPath [I -> I] (fun (k : I) => i0) (fun (k : I) => k)) => fun (s : Tw [2]) => onCover (q s i0)
def test face : (s : Tw [2]) -> Path Type1 (delayedChart maps s) Type := fun (s : Tw [2]) => refl
