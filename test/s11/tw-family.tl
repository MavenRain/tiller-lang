def bad : (P : I -> Type) -> (x : P i0) -> (y : P i1) -> Type := fun (P : I -> Type) => fun (x : P i0) => fun (y : P i1) => TwPathP [P] x y
