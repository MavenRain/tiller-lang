def F : Type := Fx [8, 2]
def Key : Type := quot (cell {a, b}) by Tags
def Table : Type := quot (cocell {at : Key -> F}) by Depth 1
def bad : (t : Table) -> (x : F) -> Path F ((fxLookup [Table] 0 1) t x) ((fxLookup [Table] 1 1) t x) := fun (t : Table) => fun (x : F) => refl
