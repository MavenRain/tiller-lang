def axisUnit : Vec := tensor [Vec] {half one, half (neg one), half one, half one}
def state : Vec := capture (token (make Piece begin)) (token (make Piece red))
def residual : Vec := ablate state axisUnit
def remaining : F := dot residual axisUnit
def Ablation : Type := quot (cocell {norm : F, state : Vec, error : F}) by Depth 1
def test rounded : Path Ablation (pack Ablation {norm => dot axisUnit axisUnit, state => residual, error => remaining}) (pack Ablation {norm => one, state => tensor [Vec] {fx [F] 1770, fx [F] 980, fx [F] -1139, fx [F] 352}, error => fx [F] 1}) := refl
