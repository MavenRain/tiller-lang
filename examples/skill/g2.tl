def hidden : Vec := capture prefix (token (make Piece gray))
def threshold : F := dot direction (average (cloud warmA warmB coolA coolB))
def score : F := dot direction hidden
def vote : Bit := probe direction hidden threshold
def Reading : Type := quot (cocell {value : F, cutoff : F, label : Bit}) by Depth 1
def test classifies : Path Reading (pack Reading {value => score, cutoff => threshold, label => vote}) (pack Reading {value => fx [F] 2076, cutoff => fx [F] 661, label => make Bit positive}) := refl
