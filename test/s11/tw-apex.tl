-- The common middle stays canonical through an open dimension computation.
def top : TwPath [I] i1 i1 := twist [i1] refl refl
def test middle : (s : Tw [2]) -> Path (Tw [2]) (left [top s]) (right [i1]) := fun (s : Tw [2]) => refl
def through : (s : Tw [2]) -> (f : Tw [2] -> I) -> Path I (f (right [top s])) (f (left [i1])) := fun (s : Tw [2]) => fun (f : Tw [2] -> I) => refl
