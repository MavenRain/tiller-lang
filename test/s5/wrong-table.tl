def F : Type := Fx [8, 2]
def I2 : Type := quot (cell {l, r}) by Tags
def T : Type := quot (cocell {at : I2 -> F}) by Depth 1
def tab : T := pack T {at => fold I2 F {l => fx [F] 1, r => fx [F] 2}}
def bad : Path F ((fxLookup [T] 0 1) tab (fx [F] 1)) (fx [F] 1) := refl
