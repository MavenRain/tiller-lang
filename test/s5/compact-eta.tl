def F : Type := Fx [16, 6]
def I2 : Type := quot (cell {l, r}) by Tags
def T : Type := quot (cocell {at : I2 -> F}) by Depth 1
def at : T -> I2 -> F := observe T {at}
def rebuild : T -> T := fun (t : T) => pack T {at => fun (i : I2) => at t i}
def eta : (t : T) -> Path T (rebuild t) t := fun (t : T) => refl
def dependent : (A : T -> Type) -> (t : T) -> (p : A t) -> Path (A (rebuild t)) p p := fun (A : T -> Type) => fun (t : T) => fun (p : A t) => refl
