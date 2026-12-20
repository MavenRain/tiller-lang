def F : Type := Fx [4, 1]
def Lanes : Type := Tensor [2, 4] F
def operations : Lanes := tensor [Lanes] {(fxMul [F]) (fx [F] -3) (fx [F] 3), (fxMul [F]) (fx [F] -5) (fx [F] 3), (fxDiv [F] -2) (fx [F] -7), (fxNeg [F]) (fx [F] -8), (fxMul [F]) (fx [F] -8) (fx [F] 7), (fxAdd [F]) (fx [F] 7) (fx [F] 1), (fxMax [F]) (fx [F] -3) (fx [F] -3), (fxSub [F]) (fx [F] -8) (fx [F] 1)}
def test arithmetic : Path Lanes operations (tensor [Lanes] {fx [F] -4, fx [F] -8, fx [F] 4, fx [F] 7, fx [F] -8, fx [F] 7, fx [F] -3, fx [F] -8}) := refl
