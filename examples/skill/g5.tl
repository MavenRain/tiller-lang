def axisUnit : Vec := tensor [Vec] {half one, half (neg one), half one, half one}
def clean : Square := orthogonalise (dequant [F] mixWeights) axisUnit
def leakage : Vec := matVec (transpose clean) axisUnit
def Alignment : Type := quot (cocell {norm : F, components : Vec}) by Depth 1
def test perpendicular : Path Alignment (pack Alignment {norm => dot axisUnit axisUnit, components => leakage}) (pack Alignment {norm => one, components => tensor [Vec] {zero, zero, zero, zero}}) := refl
