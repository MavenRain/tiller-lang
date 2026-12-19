def F : Type := Fx [8, 2]
def I2 : Type := quot (cell {l, r}) by Tags
def T : Type := quot (cocell {at : I2 -> F}) by Depth 1
def bad : T -> F -> F := fxLookup [T] 0 0
