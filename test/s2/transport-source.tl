def bad : (F : I -> Type) -> F i1 -> F i1 := fun (F : I -> Type) => fun (x : F i1) => -- wrong source
transport F x
