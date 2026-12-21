def through : (p : Path I i0 i0) -> TwPath [I] i0 i0 := fun (p : Path I i0 i0) => twist [i0] p refl
def bad : (p : Path I i0 i0) -> (s : Tw [2]) -> Path I (through p s) i0 := fun (p : Path I i0 i0) => fun (s : Tw [2]) => refl
