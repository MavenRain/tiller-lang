def identity : I -> I := fun (i : I) => i
def atZero : Path I (identity i0) i0 := refl
def atOne : Path I (identity i1) i1 := refl
