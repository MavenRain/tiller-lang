def identity : I -> I := fun (i : I) => i
def good : Path I (identity i0) i0 := refl
def bad : Path I i0 i1 := refl
def later : I := i0
