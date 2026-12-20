-- Load after llama.tl. Only the last token receives the offset.
def Layer : Type := quot (cell {embedding, residual}) by Tags
def inputLayer : Layer := make Layer embedding
def outputLayer : Layer := make Layer residual
def isOutput : Layer -> Bit := fold Layer Bit {embedding => make Bit negative, residual => make Bit positive}
def inject : Vec -> Vec -> F -> Vec := fun (h : Vec) => fun (v : Vec) => fun (amount : F) => add h (scale v amount)
def contrast : Token -> Token -> Token -> Token -> Vec := fun (p : Token) => fun (q : Token) => fun (s : Token) => fun (t : Token) => sub (capture p q) (capture s t)
def positiveOnly : Vec -> Vec -> Vec -> F -> Vec := fun (h : Vec) => fun (r : Vec) => fun (v : Vec) => fun (amount : F) => inject h v (choose (probe r h zero) amount zero)
-- Supply a unit direction for an orthogonal projection. Zero removes nothing.
def project : Vec -> Vec -> Vec := fun (h : Vec) => fun (r : Vec) => scale r (dot h r)
def ablate : Vec -> Vec -> Vec := fun (h : Vec) => fun (r : Vec) => sub h (project h r)
-- The contiguous GGUF axis is the input. Work across output components.
def transpose : Square -> Square := fun (w : Square) => cloud (vector (fun (j : Slot) => (tensorAt [Square]) w a j)) (vector (fun (j : Slot) => (tensorAt [Square]) w b j)) (vector (fun (j : Slot) => (tensorAt [Square]) w c j)) (vector (fun (j : Slot) => (tensorAt [Square]) w d j))
def orthogonalise : Square -> Vec -> Square := fun (w : Square) => fun (r : Vec) => transpose (each (fun (v : Vec) => ablate v r) (transpose w))
def downColumn : Reduce -> Channel -> Vec := fun (w : Reduce) => fun (i : Channel) => vector (fun (j : Slot) => (tensorAt [Reduce]) w i j)
def downMatrix : Vec -> Vec -> Vec -> Vec -> Vec -> Vec -> Vec -> Vec -> Reduce := fun (x0 : Vec) => fun (x1 : Vec) => fun (x2 : Vec) => fun (x3 : Vec) => fun (x4 : Vec) => fun (x5 : Vec) => fun (x6 : Vec) => fun (x7 : Vec) => tensor [Reduce] {at x0 a, at x1 a, at x2 a, at x3 a, at x4 a, at x5 a, at x6 a, at x7 a, at x0 b, at x1 b, at x2 b, at x3 b, at x4 b, at x5 b, at x6 b, at x7 b, at x0 c, at x1 c, at x2 c, at x3 c, at x4 c, at x5 c, at x6 c, at x7 c, at x0 d, at x1 d, at x2 d, at x3 d, at x4 d, at x5 d, at x6 d, at x7 d}
def orthogonalDown : Reduce -> Vec -> Reduce := fun (w : Reduce) => fun (r : Vec) => downMatrix (ablate (downColumn w (coord [8] 0)) r) (ablate (downColumn w (coord [8] 1)) r) (ablate (downColumn w (coord [8] 2)) r) (ablate (downColumn w (coord [8] 3)) r) (ablate (downColumn w (coord [8] 4)) r) (ablate (downColumn w (coord [8] 5)) r) (ablate (downColumn w (coord [8] 6)) r) (ablate (downColumn w (coord [8] 7)) r)
-- Masks are exactly zero or one at the activation layout.
def inputGain : Layer -> F -> F := fun (site : Layer) => fun (gain : F) => times gain (minus one (indicator (isOutput site)))
def atResidual : Layer -> F -> F := fun (site : Layer) => fun (gain : F) => times gain (indicator (isOutput site))
def steer : Layer -> Vec -> F -> Token -> Token -> Vec := fun (site : Layer) => fun (v : Vec) => fun (gain : F) => fun (p : Token) => fun (q : Token) => inject (block (embed p) (inject (embed q) v (inputGain site gain))) v (atResidual site gain)
def controlled : Layer -> Vec -> F -> Token -> Token -> Logits := fun (site : Layer) => fun (v : Vec) => fun (gain : F) => fun (p : Token) => fun (q : Token) => logits (steer site v gain p q)
def steerOne : Layer -> Vec -> F -> Token -> Vec := fun (site : Layer) => fun (v : Vec) => fun (gain : F) => fun (q : Token) => (fun (x : Vec) => inject (finish (add x (mix (value (attentionNorm x))))) v (atResidual site gain)) (inject (embed q) v (inputGain site gain))
def controlledOne : Layer -> Vec -> F -> Token -> Logits := fun (site : Layer) => fun (v : Vec) => fun (gain : F) => fun (q : Token) => logits (steerOne site v gain q)
-- Tags adds modulo 16. Marking shifts a piece into the upper eight
-- classes. The lower eight all contribute the neutral piece.
def Mark : Type := quot (cell {omit : Piece, take : Piece}) by Tags
def offset : Bit -> Mark := fold Bit Mark {negative => (make Mark omit) (make Piece unknown), positive => (make Mark take) (make Piece unknown)}
def kept : Mark -> Piece := fold Mark Piece {omit => fun (p : Piece) => make Piece unknown, take => fun (p : Piece) => p}
def mask : Bit -> Piece -> Piece := fun (b : Bit) => fun (p : Piece) => kept ((multiply Mark) (offset b) ((make Mark omit) p))
def flip : Bit -> Bit := fold Bit Bit {negative => make Bit positive, positive => make Bit negative}
def selectPiece : Bit -> Piece -> Piece -> Piece := fun (b : Bit) => fun (x : Piece) => fun (y : Piece) => (multiply Piece) (mask b x) (mask (flip b) y)
-- Always compare the earlier subtree on the left.
def winner : Logits -> Piece -> Piece -> Piece := fun (s : Logits) => fun (x : Piece) => fun (y : Piece) => selectPiece (equal (lane s (token x)) (greater (lane s (token x)) (lane s (token y)))) x y
def greedy : Logits -> Piece := fun (s : Logits) => winner s (winner s (winner s (make Piece unknown) (make Piece begin)) (winner s (make Piece end) (make Piece red))) (winner s (winner s (make Piece gold) (make Piece blue)) (winner s (make Piece ink) (make Piece gray)))
def isEnd : Piece -> Bit := fold Piece Bit {unknown => make Bit negative, begin => make Bit negative, end => make Bit positive, red => make Bit negative, gold => make Bit negative, blue => make Bit negative, ink => make Bit negative, gray => make Bit negative}
def Length : Type := quot (cell {none => 0, more arity 1 => 1}) by Sat 2
def noneGenerated : Length := make Length none
def countStep : Length -> Length := make Length more
def countIfLive : Bit -> Length := fold Bit Length {negative => countStep noneGenerated, positive => noneGenerated}
def Completion : Type := quot (cocell {firstPiece : Piece, secondPiece : Piece, length : Length}) by Depth 1
def firstGenerated : Completion -> Piece := observe Completion {firstPiece}
def secondGenerated : Completion -> Piece := observe Completion {secondPiece}
def generatedLength : Completion -> Length := observe Completion {length}
-- Include the first generated end piece and pad unused slots with end.
def emit : Piece -> Logits -> Piece := fun (previous : Piece) => fun (s : Logits) => selectPiece (isEnd previous) (make Piece end) (greedy s)
def continuePair : Piece -> Piece -> Completion := fun (q : Piece) => fun (t : Piece) => pack Completion {firstPiece => t, secondPiece => emit t (forward (token q) (token t)), length => (multiply Length) (countIfLive (isEnd q)) (countIfLive (isEnd t))}
def generate : Piece -> Piece -> Completion := fun (p : Piece) => fun (q : Piece) => continuePair q (emit q (forward (token p) (token q)))
def generateOne : Piece -> Completion := fun (q : Piece) => continuePair q (emit q (logits (initial (token q))))
