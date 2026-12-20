-- A positive offset at both sites on the single-token path.
def t : Token := token (make Piece begin)
def v : Vec := tensor [Vec] {half one, half (neg one), half one, half one}
def shifted : Vec := add (embed t) v
def before : Logits := controlledOne inputLayer v one t
def after : Logits := controlledOne outputLayer v one t
def Both : Type := quot (cocell {before : Logits, after : Logits}) by Depth 1
def test singleControl : Path Both (pack Both {before => before, after => after}) (pack Both {before => logits (finish (add shifted (mix (value (attentionNorm shifted))))), after => logits (add (initial t) v)}) := refl
