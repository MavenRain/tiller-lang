def proof section : (F : I -> Type) -> (s : (i : I) -> F i) -> PathP F (s i0) (s i1) := fun (F : I -> Type) => fun (s : (i : I) -> F i) => fun (i : I) => s i
