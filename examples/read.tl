def prefix : Token := token (make Piece begin)
def prompt : Token := token (make Piece gray)
def hidden : Vec := capture prefix prompt
def prediction : Logits := forward prefix prompt
def warmA : Vec := capture prefix (token (make Piece red))
def warmB : Vec := capture prefix (token (make Piece gold))
def coolA : Vec := capture prefix (token (make Piece blue))
def coolB : Vec := capture prefix (token (make Piece ink))
def direction : Vec := meanDifference warmA warmB coolA coolB
def threshold : F := dot direction (average (cloud warmA warmB coolA coolB))
def score : F := dot direction hidden
def vote : Bit := probe direction hidden threshold
-- Changing the pieces changes the observation. The law checks that
-- decoding the captured state agrees with the complete forward pass.
def test captured : Path Logits prediction (logits hidden) := refl
