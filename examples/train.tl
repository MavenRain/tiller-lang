-- Fit the two objectives independently on begin followed by red, gold, blue and ink.
def p1 : Vec := probeStep blank
def p2 : Vec := probeStep p1
def p3 : Vec := probeStep p2
def probeWeights : Vec := probeStep p3
def firstProbeGradient : Vec := probeDerivative blank unitLoss
def probeLosses : History := tensor [History] {readLoss (probeLoss blank), readLoss (probeLoss p1), readLoss (probeLoss p2), readLoss (probeLoss p3), readLoss (probeLoss probeWeights)}
def probabilities : Vec := confidence probeWeights hiddenStates
def predictions : Votes := classify probeWeights hiddenStates
def fitted : Votes := pack Votes {red => make Bit positive, gold => make Bit positive, blue => make Bit negative, ink => make Bit negative}
def ProbeReport : Type := quot (cocell {losses : History, votes : Votes}) by Depth 1
def test classifier : Path ProbeReport (pack ProbeReport {losses => probeLosses, votes => predictions}) (pack ProbeReport {losses => tensor [History] {fx [F] 1420, fx [F] 1166, fx [F] 996, fx [F] 860, fx [F] 767}, votes => fitted}) := refl
-- Both factors receive the gradient of the same pre-update parameters.
def u1 : Wide := adaptationStep initialFactors
def u2 : Wide := adaptationStep u1
def u3 : Wide := adaptationStep u2
def trained : Wide := adaptationStep u3
def representationLosses : History := tensor [History] {readLoss (representationLoss initialFactors), readLoss (representationLoss u1), readLoss (representationLoss u2), readLoss (representationLoss u3), readLoss (representationLoss trained)}
def firstBGradient : Vec := hi (representationDerivative initialFactors unitLoss)
def adapterA : FactorA := asA (lo trained)
def adapterB : FactorB := asB (hi trained)
def redContext : Vec := row contexts a
def redUpdate : Vec := rankOne trained redContext
def adaptedStates : Cloud := each finish (adjusted trained)
def adaptedRed : Vec := row adaptedStates a
def adaptedLogits : Logits := logits adaptedRed
def adaptedProbabilities : Vec := confidence probeWeights adaptedStates
def adaptedPredictions : Votes := classify probeWeights adaptedStates
def AdapterReport : Type := quot (cocell {losses : History, left : FactorA, right : FactorB, votes : Votes}) by Depth 1
def test adapted : Path AdapterReport (pack AdapterReport {losses => representationLosses, left => adapterA, right => adapterB, votes => adaptedPredictions}) (pack AdapterReport {losses => tensor [History] {fx [F] 117, fx [F] 64, fx [F] 34, fx [F] 17, fx [F] 8}, left => tensor [FactorA] {fx [F] 1102, fx [F] 1098, fx [F] -1080, fx [F] 1120}, right => tensor [FactorB] {fx [F] 754, fx [F] 383, fx [F] -296, fx [F] 293}, votes => fitted}) := refl
