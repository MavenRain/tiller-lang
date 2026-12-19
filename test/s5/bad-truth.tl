def F : Type := Fx [8, 2]
def B : Type := quot (cell {no, yes, maybe}) by Tags
def bad : F -> F -> B := fxEq [F, B]
