def prefix : Token := token (make Piece begin)
def warmA : Vec := capture prefix (token (make Piece red))
def warmB : Vec := capture prefix (token (make Piece gold))
def coolA : Vec := capture prefix (token (make Piece blue))
def coolB : Vec := capture prefix (token (make Piece ink))
def direction : Vec := meanDifference warmA warmB coolA coolB
def test separates : Path Vec direction (tensor [Vec] {fx [F] 3169, fx [F] 1610, fx [F] -1264, fx [F] 1246}) := refl
