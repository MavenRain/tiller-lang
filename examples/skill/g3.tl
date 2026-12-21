def prefix : Token := token (make Piece begin)
def blueState : Vec := capture prefix (token (make Piece blue))
def redState : Vec := capture prefix (token (make Piece red))
def displacement : Vec := sub redState blueState
def shifted : Vec := inject blueState displacement (half one)
def original : Piece := greedy (logits blueState)
def changed : Piece := greedy (logits shifted)
def Intervention : Type := quot (cocell {state : Vec, before : Piece, after : Piece}) by Depth 1
def test redirects : Path Intervention (pack Intervention {state => shifted, before => original, after => changed}) (pack Intervention {state => tensor [Vec] {fx [F] 523, fx [F] -151, fx [F] -12, fx [F] 251}, before => make Piece ink, after => make Piece end}) := refl
