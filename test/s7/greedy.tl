-- Strict increase wins. A tie goes to the earliest vocabulary position.
def flat : Logits := wide (fun (i : Channel) => neg one)
def tied : Logits := tensor [Logits] {neg one, zero, zero, one, neg one, one, zero, one}
def late : Logits := tensor [Logits] {zero, zero, zero, zero, zero, zero, zero, one}
def firstWinner : Piece := greedy flat
def tiedWinner : Piece := greedy tied
def lastWinner : Piece := greedy late
def Winners : Type := quot (cocell {flat : Piece, tied : Piece, last : Piece, peak : F}) by Depth 1
def test priorityOrder : Path Winners (pack Winners {flat => firstWinner, tied => tiedWinner, last => lastWinner, peak => lane tied (token tiedWinner)}) (pack Winners {flat => make Piece unknown, tied => make Piece red, last => make Piece gray, peak => one}) := refl
def bos : Piece := make Piece begin
def eos : Piece := make Piece end
def warm : Piece := make Piece red
def cool : Piece := make Piece ink
def unknownPiece : Piece := make Piece unknown
def emptyOutput : Completion := generate bos eos
def stopFirst : Completion := generateOne bos
def stopSecond : Completion := generate bos unknownPiece
def fullOutput : Completion := generate bos warm
def coolOutput : Completion := generate (make Piece red) (make Piece blue)
def test alreadyDone : Path Completion emptyOutput (pack Completion {firstPiece => eos, secondPiece => eos, length => noneGenerated}) := refl
def test firstStop : Path Completion stopFirst (pack Completion {firstPiece => eos, secondPiece => eos, length => countStep noneGenerated}) := refl
def test slide : Path Completion stopSecond (pack Completion {firstPiece => bos, secondPiece => eos, length => countStep (countStep noneGenerated)}) := refl
def test reachesCap : Path Completion fullOutput (pack Completion {firstPiece => warm, secondPiece => warm, length => countStep (countStep noneGenerated)}) := refl
def test coolCap : Path Completion coolOutput (pack Completion {firstPiece => cool, secondPiece => cool, length => countStep (countStep noneGenerated)}) := refl
