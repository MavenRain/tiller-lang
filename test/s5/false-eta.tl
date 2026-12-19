def F : Type := Fx [16, 8]
def Key : Type := quot (cell {l, r}) by Tags
def T : Type := quot (cocell {at : Key -> F}) by Depth 1
def at : T -> Key -> F := observe T {at}
def first : T -> T := fun (t : T) => pack T {at => fun (i : Key) => at t (make Key l)}
def bad : (t : T) -> Path T (first t) t := fun (t : T) => refl
