def Bool : Type := quot (cell {no, yes}) by Tags
def bad : Type := Trunc [Bool, fun (x : Bool) => fun (y : Bool) => refl]
