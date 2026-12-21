def axisUnit : Vec := tensor [Vec] {half one, half (neg one), half one, half one}
def state : Vec := capture (token (make Piece begin)) (token (make Piece red))
def residual : Vec := ablate state axisUnit
def remaining : F := dot residual axisUnit
def test exactZero : Path F remaining zero := refl
