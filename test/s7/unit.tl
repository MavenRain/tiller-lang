-- A non-axis unit direction. The residual dot can retain a rounding tick.
def r : Vec := tensor [Vec] {half one, half (neg one), half one, half one}
def state : Vec := capture (coord [8] 1) (coord [8] 3)
def projection : Vec := project state r
def residual : Vec := ablate state r
def remaining : F := dot residual r
def Decomposition : Type := quot (cocell {norm : F, parallel : Vec, residual : Vec, error : F}) by Depth 1
def test finiteError : Path Decomposition (pack Decomposition {norm => dot r r, parallel => projection, residual => residual, error => remaining}) (pack Decomposition {norm => one, parallel => tensor [Vec] {fx [F] 348, fx [F] -348, fx [F] 348, fx [F] 348}, residual => tensor [Vec] {fx [F] 1770, fx [F] 980, fx [F] -1139, fx [F] 352}, error => fx [F] 1}) := refl
def cleanMix : Square := orthogonalise (dequant [F] mixWeights) r
def cleanDown : Reduce := orthogonalDown (dequant [F] downWeights) r
def mixInput : Vec := tensor [Vec] {one, zero, zero, zero}
def downInput : Wide := tensor [Wide] {one, zero, zero, zero, zero, zero, zero, zero}
def Columns : Type := quot (cocell {mix : Vec, down : Vec}) by Depth 1
def test firstColumns : Path Columns (pack Columns {mix => matVec cleanMix mixInput, down => reduce cleanDown downInput}) (pack Columns {mix => tensor [Vec] {fx [F] 168, fx [F] -40, fx [F] -120, fx [F] -88}, down => tensor [Vec] {fx [F] 328, fx [F] 312, fx [F] -280, fx [F] 264}}) := refl
