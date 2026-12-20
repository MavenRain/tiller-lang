-- One attention head, width four. A numerator of 2048 represents one.
def F : Type := Fx [16, 11]
def Vec : Type := Tensor [4] F
def Wide : Type := Tensor [8] F
def Pair : Type := Tensor [2] F
def Slot : Type := Axis [4]
def Token : Type := Axis [8]
def Bit : Type := quot (cell {negative, positive}) by Tags
def Channel : Type := Axis [8]
def Logits : Type := Tensor [8] F
def zero : F := fx [F] 0
def one : F := fx [F] 2048
def plus : F -> F -> F := fxAdd [F]
def minus : F -> F -> F := fxSub [F]
def times : F -> F -> F := fxMul [F]
def neg : F -> F := fxNeg [F]
def greater : F -> F -> F := fxMax [F]
def less : F -> F -> Bit := fxLt [F, Bit]
def equal : F -> F -> Bit := fxEq [F, Bit]
def half : F -> F := fxDiv [F] 2
def quarter : F -> F := fxDiv [F] 4
def sixth : F -> F := fxDiv [F] 6
def bitIndex : Bit -> Axis [2] := fold Bit (Axis [2]) {negative => coord [2] 0, positive => coord [2] 1}
def indicator : Bit -> F := fold Bit F {negative => zero, positive => one}
def choose : Bit -> F -> F -> F := fun (b : Bit) => fun (x : F) => fun (y : F) => (tensorAt [Pair]) (tensor [Pair] {y, x}) (bitIndex b)
def first : Pair -> F := fun (v : Pair) => (tensorAt [Pair]) v (coord [2] 0)
def second : Pair -> F := fun (v : Pair) => (tensorAt [Pair]) v (coord [2] 1)
def a : Slot := coord [4] 0
def b : Slot := coord [4] 1
def c : Slot := coord [4] 2
def d : Slot := coord [4] 3
def at : Vec -> Slot -> F := tensorAt [Vec]
def lane : Wide -> Channel -> F := tensorAt [Wide]
def vector : (Slot -> F) -> Vec := fun (f : Slot -> F) => tensor [Vec] {f a, f b, f c, f d}
def wide : (Channel -> F) -> Wide := fun (f : Channel -> F) => tensor [Wide] {f (coord [8] 0), f (coord [8] 1), f (coord [8] 2), f (coord [8] 3), f (coord [8] 4), f (coord [8] 5), f (coord [8] 6), f (coord [8] 7)}
def zip : (F -> F -> F) -> Vec -> Vec -> Vec := fun (op : F -> F -> F) => fun (x : Vec) => fun (y : Vec) => vector (fun (i : Slot) => op (at x i) (at y i))
def add : Vec -> Vec -> Vec := zip plus
def sub : Vec -> Vec -> Vec := zip minus
def product : Vec -> Vec -> Vec := zip times
def scale : Vec -> F -> Vec := fun (x : Vec) => fun (s : F) => vector (fun (i : Slot) => times (at x i) s)
def sum : Vec -> F := fun (x : Vec) => plus (plus (at x a) (at x b)) (plus (at x c) (at x d))
def dot : Vec -> Vec -> F := fun (x : Vec) => fun (y : Vec) => sum (product x y)
def probe : Vec -> Vec -> F -> Bit := fun (v : Vec) => fun (x : Vec) => fun (threshold : F) => less threshold (dot v x)
-- Exponential knots are a quarter apart. Extend by a local cubic.
def Knots : Type := Tensor [17] F
def Curve : Type := quot (cocell {value : Axis [17] -> F}) by Depth 1
def knots : Knots -> F -> F := fun (v : Knots) => (fxLookup [Curve] -8192 512) (pack Curve {value => (tensorAt [Knots]) v})
def expBase : F -> F := knots (tensor [Knots] {fx [F] 38, fx [F] 48, fx [F] 62, fx [F] 79, fx [F] 102, fx [F] 131, fx [F] 168, fx [F] 216, fx [F] 277, fx [F] 356, fx [F] 457, fx [F] 587, fx [F] 753, fx [F] 967, fx [F] 1242, fx [F] 1595, fx [F] 2048})
def floorKnot : F -> F := knots (tensor [Knots] {fx [F] -8192, fx [F] -7680, fx [F] -7168, fx [F] -6656, fx [F] -6144, fx [F] -5632, fx [F] -5120, fx [F] -4608, fx [F] -4096, fx [F] -3584, fx [F] -3072, fx [F] -2560, fx [F] -2048, fx [F] -1536, fx [F] -1024, fx [F] -512, zero})
def cubic : F -> F := fun (r : F) => plus (plus one r) (plus (half (times r r)) (sixth (times (times r r) r)))
def boundedExp : F -> F := fun (x : F) => times (expBase x) (cubic (minus x (floorKnot x)))
def expNeg : F -> F := fun (x : F) => boundedExp (greater (fx [F] -8192) (minus x (greater zero x)))
def reciprocalStep : F -> F -> F := fun (x : F) => fun (y : F) => times y (minus (fx [F] 4096) (times x y))
def fourSteps : (F -> F) -> F -> F := fun (step : F -> F) => fun (x : F) => step (step (step (step x)))
def reciprocal : F -> F := fun (x : F) => fourSteps (reciprocalStep x) (fx [F] 1024)
def distribute : F -> F -> F -> Pair := fun (x : F) => fun (y : F) => fun (s : F) => tensor [Pair] {times x s, times y s}
def masses : F -> F -> Pair := fun (x : F) => fun (y : F) => distribute x y (reciprocal (plus x y))
def softmax2 : F -> F -> Pair := fun (x : F) => fun (y : F) => masses (expNeg (minus x (greater x y))) (expNeg (minus y (greater x y)))
def silu : F -> F := fun (x : F) => times x (second (softmax2 zero x))
-- Midpoint seeds for the intervals below and above one half.
def Seeds : Type := Tensor [32] F
def Tab : Type := quot (cocell {value : Axis [32] -> F}) by Depth 1
def table : Seeds -> Tab := fun (v : Seeds) => pack Tab {value => (tensorAt [Seeds]) v}
def small : F -> F := (fxLookup [Tab] 0 32) (table (tensor [Seeds] {fx [F] 23170, fx [F] 13377, fx [F] 10362, fx [F] 8758, fx [F] 7723, fx [F] 6986, fx [F] 6426, fx [F] 5983, fx [F] 5620, fx [F] 5316, fx [F] 5056, fx [F] 4831, fx [F] 4634, fx [F] 4459, fx [F] 4303, fx [F] 4162, fx [F] 4033, fx [F] 3917, fx [F] 3809, fx [F] 3710, fx [F] 3619, fx [F] 3533, fx [F] 3454, fx [F] 3380, fx [F] 3310, fx [F] 3245, fx [F] 3183, fx [F] 3124, fx [F] 3069, fx [F] 3017, fx [F] 2967, fx [F] 2919}))
def large : F -> F := (fxLookup [Tab] 0 1024) (table (tensor [Seeds] {fx [F] 4096, fx [F] 2365, fx [F] 1832, fx [F] 1548, fx [F] 1365, fx [F] 1235, fx [F] 1136, fx [F] 1058, fx [F] 993, fx [F] 940, fx [F] 894, fx [F] 854, fx [F] 819, fx [F] 788, fx [F] 761, fx [F] 736, fx [F] 713, fx [F] 692, fx [F] 673, fx [F] 656, fx [F] 640, fx [F] 625, fx [F] 611, fx [F] 597, fx [F] 585, fx [F] 574, fx [F] 563, fx [F] 552, fx [F] 543, fx [F] 533, fx [F] 524, fx [F] 516}))
def improve : F -> F -> F := fun (x : F) => fun (y : F) => times y (minus (fx [F] 3072) (half (times (times x y) y)))
def invSeed : F -> F := fun (x : F) => choose (less x (fx [F] 1024)) (small x) (large x)
def refine : F -> F := fun (x : F) => fourSteps (improve x) (invSeed x)
def floorNorm : F := fx [F] 32
def invRoot : F -> F := fun (x : F) => refine (greater floorNorm x)
def rms : Vec -> Vec -> Vec := fun (gain : Vec) => fun (x : Vec) => product (scale x (invRoot (plus (quarter (dot x x)) (fx [F] 1)))) gain
-- Position zero is the identity. Position one rotates consecutive pairs.
def rotate : Vec -> Vec := fun (x : Vec) => tensor [Vec] {minus (times (at x a) (fx [F] 1107)) (times (at x b) (fx [F] 1723)), plus (times (at x a) (fx [F] 1723)) (times (at x b) (fx [F] 1107)), minus (at x c) (times (at x d) (fx [F] 20)), plus (times (at x c) (fx [F] 20)) (at x d)}
-- Four labelled observations. The first two form the positive class.
def Cloud : Type := Tensor [4, 4] F
def cloud : Vec -> Vec -> Vec -> Vec -> Cloud := fun (p : Vec) => fun (q : Vec) => fun (r : Vec) => fun (s : Vec) => tensor [Cloud] {at p a, at p b, at p c, at p d, at q a, at q b, at q c, at q d, at r a, at r b, at r c, at r d, at s a, at s b, at s c, at s d}
def row : Cloud -> Slot -> Vec := fun (z : Cloud) => fun (j : Slot) => vector (fun (i : Slot) => (tensorAt [Cloud]) z i j)
def each : (Vec -> Vec) -> Cloud -> Cloud := fun (f : Vec -> Vec) => fun (z : Cloud) => cloud (f (row z a)) (f (row z b)) (f (row z c)) (f (row z d))
-- Each lookup returns one quarter of the midpoint of an eight-unit band.
-- The four remainders fit in [-16, 16). Only their mean needs rounding.
def Bands : Type := quot (cocell {value : Slot -> F}) by Depth 1
def share : F -> F := (fxLookup [Bands] -32768 16384) (pack Bands {value => at (tensor [Vec] {fx [F] -6144, neg one, one, fx [F] 6144})})
def recombine : Vec -> Vec -> F := fun (x : Vec) => fun (parts : Vec) => plus (sum parts) (quarter (sum (sub x (scale parts (fx [F] 8192)))))
def meanLane : Vec -> F := fun (x : Vec) => recombine x (vector (fun (i : Slot) => share (at x i)))
def average : Cloud -> Vec := fun (z : Cloud) => vector (fun (i : Slot) => meanLane (vector (fun (j : Slot) => (tensorAt [Cloud]) z i j)))
def mean2 : Vec -> Vec -> Vec := fun (x : Vec) => fun (y : Vec) => average (cloud x x y y)
def meanDifference : Vec -> Vec -> Vec -> Vec -> Vec := fun (p : Vec) => fun (q : Vec) => fun (r : Vec) => fun (s : Vec) => sub (mean2 p q) (mean2 r s)
def centered : Cloud -> Cloud := fun (z : Cloud) => each (fun (x : Vec) => sub x (average z)) z
def variances : Cloud -> Vec := fun (z : Cloud) => average (each (fun (x : Vec) => product x x) z)
-- Prefer the earliest coordinate on equal variance.
def peak : Vec -> F := fun (x : Vec) => greater (greater (at x a) (at x b)) (greater (at x c) (at x d))
def priority : F -> F -> F -> Vec := fun (p : F) => fun (q : F) => fun (r : F) => tensor [Vec] {p, times (minus one p) q, times (times (minus one p) (minus one q)) r, times (times (minus one p) (minus one q)) (minus one r)}
def start : Vec -> Vec := fun (x : Vec) => priority (indicator (equal (at x a) (peak x))) (indicator (equal (at x b) (peak x))) (indicator (equal (at x c) (peak x)))
def covariance : Cloud -> Vec -> Vec := fun (z : Cloud) => fun (v : Vec) => average (each (fun (x : Vec) => scale x (dot x v)) z)
def unitFactor : F -> F := fun (x : F) => choose (less x floorNorm) zero (invRoot x)
def unitVector : Vec -> Vec := fun (x : Vec) => scale x (unitFactor (dot x x))
def power : Cloud -> Vec -> Vec := fun (z : Cloud) => fun (v : Vec) => unitVector (covariance z v)
def five : (Vec -> Vec) -> Vec -> Vec := fun (step : Vec -> Vec) => fun (v : Vec) => step (step (step (step (step v))))
def orient : Vec -> Vec -> Vec := fun (initial : Vec) => fun (v : Vec) => scale v (choose (less (dot initial v) zero) (neg one) one)
def iterate : Cloud -> Vec -> Vec := fun (z : Cloud) => fun (initial : Vec) => orient initial (five (power z) initial)
def principal : Cloud -> Vec := fun (z : Cloud) => iterate z (start (variances z))
def pca : Vec -> Vec -> Vec -> Vec -> Vec := fun (p : Vec) => fun (q : Vec) => fun (r : Vec) => fun (s : Vec) => principal (centered (cloud p q r s))
def evaluate : Vec -> Cloud -> Vec := fun (v : Vec) => fun (z : Cloud) => vector (fun (i : Slot) => dot v (row z i))
def fraction : Bit -> Bit -> Bit -> Bit -> F := fun (p : Bit) => fun (q : Bit) => fun (r : Bit) => fun (s : Bit) => quarter (plus (plus (indicator p) (indicator q)) (plus (minus one (indicator r)) (minus one (indicator s))))
-- GGUF rows have a contiguous input axis. No reduction changes order.
def Square : Type := Tensor [4, 4] F
def Expand : Type := Tensor [4, 8] F
def Reduce : Type := Tensor [8, 4] F
def column : Expand -> Channel -> Vec := fun (w : Expand) => fun (j : Channel) => vector (fun (i : Slot) => (tensorAt [Expand]) w i j)
def matVec : Square -> Vec -> Vec := fun (w : Square) => fun (x : Vec) => vector (fun (j : Slot) => dot (row w j) x)
def expand : Expand -> Vec -> Wide := fun (w : Expand) => fun (x : Vec) => wide (fun (j : Channel) => dot (column w j) x)
def lo : Wide -> Vec := fun (x : Wide) => tensor [Vec] {lane x (coord [8] 0), lane x (coord [8] 1), lane x (coord [8] 2), lane x (coord [8] 3)}
def hi : Wide -> Vec := fun (x : Wide) => tensor [Vec] {lane x (coord [8] 4), lane x (coord [8] 5), lane x (coord [8] 6), lane x (coord [8] 7)}
def dot8 : Wide -> Wide -> F := fun (x : Wide) => fun (y : Wide) => plus (dot (lo x) (lo y)) (dot (hi x) (hi y))
def reduce : Reduce -> Wide -> Vec := fun (w : Reduce) => fun (x : Wide) => vector (fun (j : Slot) => dot8 (wide (fun (i : Channel) => (tensorAt [Reduce]) w i j)) x)
-- This vocabulary consists of whole pieces in GGUF token order.
def Piece : Type := quot (cell {unknown, begin, end, red, gold, blue, ink, gray}) by Tags
def token : Piece -> Token := fold Piece Token {unknown => coord [8] 0, begin => coord [8] 1, end => coord [8] 2, red => coord [8] 3, gold => coord [8] 4, blue => coord [8] 5, ink => coord [8] 6, gray => coord [8] 7}
def embeddingWeights : Tensor [4, 8] "F32" := weights "token_embd.weight"
def attentionGain : Tensor [4] "F32" := weights "blk.0.attn_norm.weight"
def queryWeights : Tensor [4, 4] "F32" := weights "blk.0.attn_q.weight"
def keyWeights : Tensor [4, 4] "F32" := weights "blk.0.attn_k.weight"
def valueWeights : Tensor [4, 4] "F32" := weights "blk.0.attn_v.weight"
def mixWeights : Tensor [4, 4] "F32" := weights "blk.0.attn_output.weight"
def ffnGain : Tensor [4] "F32" := weights "blk.0.ffn_norm.weight"
def gateWeights : Tensor [4, 8] "F32" := weights "blk.0.ffn_gate.weight"
def upWeights : Tensor [4, 8] "F32" := weights "blk.0.ffn_up.weight"
def downWeights : Tensor [8, 4] "F32" := weights "blk.0.ffn_down.weight"
def outputGain : Tensor [4] "F32" := weights "output_norm.weight"
def headWeights : Tensor [4, 8] "F32" := weights "output.weight"
def embed : Token -> Vec := column (dequant [F] embeddingWeights)
def attentionNorm : Vec -> Vec := rms (dequant [F] attentionGain)
def query : Vec -> Vec := matVec (dequant [F] queryWeights)
def key : Vec -> Vec := matVec (dequant [F] keyWeights)
def value : Vec -> Vec := matVec (dequant [F] valueWeights)
def mix : Vec -> Vec := matVec (dequant [F] mixWeights)
def feedNorm : Vec -> Vec := rms (dequant [F] ffnGain)
def gate : Vec -> Wide := expand (dequant [F] gateWeights)
def up : Vec -> Wide := expand (dequant [F] upWeights)
def down : Wide -> Vec := reduce (dequant [F] downWeights)
def outputNorm : Vec -> Vec := rms (dequant [F] outputGain)
def head : Vec -> Logits := expand (dequant [F] headWeights)
-- The first position sees only itself. At position one the denominator
-- ranges over the two keys, scaled by the square root of the head width.
def attentionScores : Vec -> Vec -> Vec -> Pair := fun (q : Vec) => fun (past : Vec) => fun (current : Vec) => tensor [Pair] {half (dot q past), half (dot q current)}
def softmax : Pair -> Pair := fun (x : Pair) => softmax2 (first x) (second x)
def blend : Pair -> Vec -> Vec -> Vec := fun (mass : Pair) => fun (past : Vec) => fun (current : Vec) => add (scale past (first mass)) (scale current (second mass))
def attention : Vec -> Vec -> Vec := fun (past : Vec) => fun (x : Vec) => blend (softmax (attentionScores (rotate (query x)) (key past) (rotate (key x)))) (value past) (value x)
def swiglu : Wide -> Wide -> Wide := fun (g : Wide) => fun (u : Wide) => wide (fun (i : Channel) => times (silu (lane g i)) (lane u i))
def ffn : Vec -> Vec := fun (x : Vec) => down (swiglu (gate x) (up x))
def finish : Vec -> Vec := fun (x : Vec) => add x (ffn (feedNorm x))
def initial : Token -> Vec := fun (t : Token) => finish (add (embed t) (mix (value (attentionNorm (embed t)))))
def block : Vec -> Vec -> Vec := fun (past : Vec) => fun (x : Vec) => finish (add x (mix (attention (attentionNorm past) (attentionNorm x))))
def capture : Token -> Token -> Vec := fun (p : Token) => fun (q : Token) => block (embed p) (embed q)
def logits : Vec -> Logits := fun (h : Vec) => head (outputNorm h)
def forward : Token -> Token -> Logits := fun (p : Token) => fun (q : Token) => logits (capture p q)
