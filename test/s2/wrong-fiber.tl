def bad : (F : I -> Type) -> (x : F i0) -> PathP F x x := fun (F : I -> Type) => fun (x : F i0) => refl
