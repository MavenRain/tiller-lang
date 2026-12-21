def F : Type := Fx [5, 1]
def Grid : Type := Tensor [2, 2] F
def Flag : Type := quot (cell {off, on}) by Tags
def Sample : Type := quot (cocell {cells : Grid, clipped : Flag}) by Depth 1
def half : F := (fxDiv [F] -2) (fx [F] -7)
def product : F := (fxMul [F]) half (fx [F] -7)
def low : F := (fxSub [F]) product half
def lanes : Grid := tensor [Grid] {half, product, low, half}
def changed : Flag := (fxLt [F, Flag]) low product
def test shared : Path Sample (pack Sample {cells => lanes, clipped => changed}) (pack Sample {cells => tensor [Grid] {fx [F] 4, fx [F] -14, fx [F] -16, fx [F] 4}, clipped => make Flag on}) := refl
