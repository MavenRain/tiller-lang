-- The changing function always takes zero to the right end.
def points : TwPath [I -> Tw [2]] (fun (i : I) => right [i0]) (fun (i : I) => right [i]) := twist [fun (i : I) => right [i]] (fun (i : I) => fun (j : I) => right [meet i j]) refl
def test end : (s : Tw [2]) -> (p : TwPath [I] i0 i1) -> Path I (p (points s i0)) i1 := fun (s : Tw [2]) => fun (p : TwPath [I] i0 i1) => refl
