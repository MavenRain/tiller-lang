-- A non-square projection and the transposed embedding convention.
def A : Type := Tensor [4, 2] F
def B : Type := Tensor [2, 8] F
def E : Type := Tensor [2, 4] F
def factorA : A := tensor [A] {one, zero, neg one, zero, zero, half one, zero, neg (half one)}
def factorB : B := tensor [B] {fx [F] 512, fx [F] -256, fx [F] 1024, fx [F] 512, fx [F] -512, fx [F] 256, zero, fx [F] 1024, zero, fx [F] -1024, fx [F] -1024, fx [F] -512, fx [F] 256, zero, fx [F] -256, fx [F] 256}
def embeddingB : E := tensor [E] {one, zero, zero, half one, neg one, zero, zero, neg (half one)}
def stimulus : Vec := tensor [Vec] {fx [F] 1024, fx [F] 512, fx [F] -512, fx [F] -1024}
def basis : Axis [2] -> Vec := fun (j : Axis [2]) => vector (fun (i : Slot) => (tensorAt [A]) factorA i j)
def compressed : Pair := tensor [Pair] {dot (basis (coord [2] 0)) stimulus, dot (basis (coord [2] 1)) stimulus}
def rowB : Token -> Pair := fun (j : Token) => tensor [Pair] {(tensorAt [B]) factorB (coord [2] 0) j, (tensorAt [B]) factorB (coord [2] 1) j}
def rowE : Slot -> Pair := fun (j : Slot) => tensor [Pair] {(tensorAt [E]) embeddingB (coord [2] 0) j, (tensorAt [E]) embeddingB (coord [2] 1) j}
def dotPair : Pair -> Pair -> F := fun (p : Pair) => fun (q : Pair) => plus (times (first p) (first q)) (times (second p) (second q))
def headDelta : Wide := wide (fun (j : Token) => dotPair compressed (rowB j))
def picked : Pair := rowB (token (make Piece gold))
def embeddingDelta : Vec := vector (fun (j : Slot) => dotPair picked (rowE j))
def wrongRank : Tensor [1, 4] F := tensor [(Tensor [1, 4] F)] {one, zero, zero, one}
def Applied : Type := quot (cocell {headDelta : Wide, embeddingDelta : Vec}) by Depth 1
def test orientation : Path Applied (pack Applied {headDelta => headDelta, embeddingDelta => embeddingDelta}) (pack Applied {headDelta => tensor [Wide] {fx [F] 288, fx [F] 960, fx [F] -288, fx [F] 384, fx [F] -384, fx [F] -960, fx [F] 192, fx [F] -96}, embeddingDelta => tensor [Vec] {zero, fx [F] -512, zero, fx [F] 512}}) := refl
