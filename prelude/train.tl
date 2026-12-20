-- A loss has one explicit output lane. Both objectives use the same unit seed.
def Loss : Type := Tensor [1] F
def History : Type := Tensor [5] F
def Votes : Type := quot (cocell {red : Bit, gold : Bit, blue : Bit, ink : Bit}) by Depth 1
def FactorA : Type := Tensor [4, 1] F
def FactorB : Type := Tensor [1, 4] F
def loss : F -> Loss := fun (v : F) => tensor [Loss] {v}
def readLoss : Loss -> F := fun (v : Loss) => (tensorAt [Loss]) v (coord [1] 0)
def unitLoss : Loss := loss one
def blank : Vec := tensor [Vec] {zero, zero, zero, zero}
def stack : Vec -> Vec -> Wide := fun (u : Vec) => fun (v : Vec) => tensor [Wide] {at u a, at u b, at u c, at u d, at v a, at v b, at v c, at v d}
def asA : Vec -> FactorA := fun (x : Vec) => tensor [FactorA] {at x a, at x b, at x c, at x d}
def asB : Vec -> FactorB := fun (x : Vec) => tensor [FactorB] {at x a, at x b, at x c, at x d}
-- Frozen model features. The first two samples are positive.
def sampleCloud : (Token -> Vec) -> Cloud := fun (f : Token -> Vec) => cloud (f (token (make Piece red))) (f (token (make Piece gold))) (f (token (make Piece blue))) (f (token (make Piece ink)))
def beginId : Token := token (make Piece begin)
def embedded : Cloud := sampleCloud embed
def contexts : Cloud := each (fun (x : Vec) => attention (attentionNorm (embed beginId)) (attentionNorm x)) embedded
def rowsWith : (Vec -> Vec -> Vec) -> Cloud -> Cloud -> Cloud := fun (f : Vec -> Vec -> Vec) => fun (x : Cloud) => fun (y : Cloud) => cloud (f (row x a) (row y a)) (f (row x b) (row y b)) (f (row x c) (row y c)) (f (row x d) (row y d))
def residuals : Cloud := rowsWith add embedded (each mix contexts)
def hiddenStates : Cloud := each finish residuals
-- Binary cross entropy on a signed logit. Values and slopes use the
-- same 32 knots from -26/16 through 5/16. See build/reference --knots.
def lossSamples : Tab := table (tensor [Seeds] {fx [F] 368, fx [F] 390, fx [F] 412, fx [F] 436, fx [F] 462, fx [F] 488, fx [F] 516, fx [F] 545, fx [F] 576, fx [F] 608, fx [F] 642, fx [F] 677, fx [F] 714, fx [F] 752, fx [F] 792, fx [F] 834, fx [F] 878, fx [F] 924, fx [F] 971, fx [F] 1020, fx [F] 1071, fx [F] 1124, fx [F] 1180, fx [F] 1237, fx [F] 1296, fx [F] 1357, fx [F] 1420, fx [F] 1485, fx [F] 1552, fx [F] 1621, fx [F] 1692, fx [F] 1764})
def lossSlopes : Tab := table (tensor [Seeds] {fx [F] 337, fx [F] 355, fx [F] 374, fx [F] 393, fx [F] 413, fx [F] 434, fx [F] 456, fx [F] 479, fx [F] 502, fx [F] 526, fx [F] 551, fx [F] 576, fx [F] 603, fx [F] 629, fx [F] 657, fx [F] 685, fx [F] 714, fx [F] 743, fx [F] 773, fx [F] 804, fx [F] 834, fx [F] 865, fx [F] 897, fx [F] 928, fx [F] 960, fx [F] 992, fx [F] 1024, fx [F] 1056, fx [F] 1088, fx [F] 1120, fx [F] 1151, fx [F] 1183})
def softplus : F -> F := (fxLookupD [Tab] -3328 128) lossSamples lossSlopes
def signedCosts : Vec -> Loss := fun (s : Vec) => loss (quarter (sum (tensor [Vec] {softplus (neg (at s a)), softplus (neg (at s b)), softplus (at s c), softplus (at s d)})))
def probeLoss : Vec -> Loss := fun (w : Vec) => signedCosts (evaluate w hiddenStates)
def probeDerivative : Vec -> Loss -> Vec := grad [Vec] probeLoss
def probeStep : Vec -> Vec := fun (w : Vec) => sub w (scale (probeDerivative w unitLoss) (half one))
def confidence : Vec -> Cloud -> Vec := fun (w : Vec) => fun (z : Cloud) => vector (fun (i : Slot) => second (softmax2 zero (dot w (row z i))))
def classify : Vec -> Cloud -> Votes := fun (w : Vec) => fun (z : Cloud) => pack Votes {red => probe w (row z a) zero, gold => probe w (row z b) zero, blue => probe w (row z c) zero, ink => probe w (row z d) zero}
-- Adapt the attention output projection. Move the first two residuals
-- along a contrast direction and preserve the last two.
def initialA : Vec := tensor [Vec] {fx [F] 1024, fx [F] 1024, fx [F] -1024, fx [F] 1024}
def initialFactors : Wide := stack initialA blank
def rankOne : Wide -> Vec -> Vec := fun (u : Wide) => fun (x : Vec) => scale (hi u) (dot (lo u) x)
def adjusted : Wide -> Cloud := fun (u : Wide) => rowsWith add residuals (each (rankOne u) contexts)
def targetShift : Vec := scale (meanDifference (row residuals a) (row residuals b) (row residuals c) (row residuals d)) (quarter one)
def goals : Cloud := cloud (add (row residuals a) targetShift) (add (row residuals b) targetShift) (row residuals c) (row residuals d)
def squares : Cloud -> Vec := fun (z : Cloud) => vector (fun (i : Slot) => dot (row z i) (row z i))
def representationLoss : Wide -> Loss := fun (u : Wide) => loss ((fxDiv [F] 8) (sum (squares (rowsWith sub (adjusted u) goals))))
def representationDerivative : Wide -> Loss -> Wide := grad [Wide] representationLoss
def adaptationStep : Wide -> Wide := fun (u : Wide) => wide (fun (i : Channel) => minus (lane u i) (lane (representationDerivative u unitLoss) i))
