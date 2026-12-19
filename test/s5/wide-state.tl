def F : Type := Fx [16, 8]
def B : Type := quot (cell {n, y}) by Tags
def R : Type := quot (cocell {x : B}) by Depth 1
def bad : F -> R := unfold R F {x => fun (x : F) => make B n} {x => fun (x : F) => x}
