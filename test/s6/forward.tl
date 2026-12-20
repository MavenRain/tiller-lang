-- Read two warm and two cool prompts. Swap only the prefix for a control.
def prefix : Token := token (make Piece begin)
def redId : Token := token (make Piece red)
def goldId : Token := token (make Piece gold)
def blueId : Token := token (make Piece blue)
def inkId : Token := token (make Piece ink)
def grayId : Token := token (make Piece gray)
def firstEmbedding : Vec := embed prefix
def firstNorm : Vec := attentionNorm firstEmbedding
def firstKey : Vec := key firstNorm
def firstValue : Vec := value firstNorm
def firstHidden : Vec := initial prefix
def firstLogits : Logits := logits firstHidden
-- Expose the individual transformations for the first labelled prompt.
def redEmbedding : Vec := embed redId
def redNorm : Vec := attentionNorm redEmbedding
def redQuery : Vec := rotate (query redNorm)
def redKey : Vec := rotate (key redNorm)
def redValue : Vec := value redNorm
def redScores : Pair := attentionScores redQuery firstKey redKey
def redMass : Pair := softmax redScores
def redContext : Vec := blend redMass firstValue redValue
def redResidual : Vec := add redEmbedding (mix redContext)
def redFfnNorm : Vec := feedNorm redResidual
def redGate : Wide := gate redFfnNorm
def redUp : Wide := up redFfnNorm
def redProduct : Wide := swiglu redGate redUp
def redHidden : Vec := capture prefix redId
def redOutput : Vec := outputNorm redHidden
def redLogits : Logits := forward prefix redId
def goldHidden : Vec := capture prefix goldId
def goldLogits : Logits := forward prefix goldId
def blueHidden : Vec := capture prefix blueId
def blueLogits : Logits := forward prefix blueId
def inkHidden : Vec := capture prefix inkId
def inkLogits : Logits := forward prefix inkId
def alternateHidden : Vec := capture grayId redId
def alternateLogits : Logits := forward grayId redId
-- Apply both direction estimates to the same labelled population.
def population : Cloud := cloud redHidden goldHidden blueHidden inkHidden
def positiveMean : Vec := mean2 redHidden goldHidden
def negativeMean : Vec := mean2 blueHidden inkHidden
def delta : Vec := meanDifference redHidden goldHidden blueHidden inkHidden
def center : Vec := average population
def deviations : Cloud := centered population
def variance : Vec := variances deviations
def seed : Vec := start variance
def stepOne : Vec := power deviations seed
def axis : Vec := pca redHidden goldHidden blueHidden inkHidden
def scores : Vec := evaluate delta population
def cut : F := dot delta center
def redLabel : Bit := probe delta redHidden cut
def goldLabel : Bit := probe delta goldHidden cut
def blueLabel : Bit := probe delta blueHidden cut
def inkLabel : Bit := probe delta inkHidden cut
def accuracy : F := fraction redLabel goldLabel blueLabel inkLabel
def pcScores : Vec := evaluate axis population
def pcCut : F := dot axis center
def redPC : Bit := probe axis redHidden pcCut
def goldPC : Bit := probe axis goldHidden pcCut
def bluePC : Bit := probe axis blueHidden pcCut
def inkPC : Bit := probe axis inkHidden pcCut
def pcAccuracy : F := fraction redPC goldPC bluePC inkPC
-- Closed checks for the synthetic model. These records make each result
-- a single observation at its declared shape and scale.
def Raw : Type := Fx [16, 11]
def Capture : Type := Tensor [4] Raw
def Prediction : Type := Tensor [8] Raw
def Pairs : Type := Tensor [2] Raw
def Channels : Type := Tensor [8] Raw
def StimulusScores : Type := Tensor [4] Raw
def Probabilities : Type := Tensor [2] Raw
def Verdict : Type := quot (cell {negative, positive}) by Tags
def End : Type := quot (cocell {hidden : Capture, logits : Prediction}) by Depth 1
def endAt : Capture -> Prediction -> End := fun (h : Capture) => fun (y : Prediction) => pack End {hidden => h, logits => y}
def test causal : Path End (endAt firstHidden firstLogits) (endAt (tensor [Capture] {fx [Raw] 1435, fx [Raw] -749, fx [Raw] 68, fx [Raw] 1215}) (tensor [Prediction] {fx [Raw] -1169, fx [Raw] 538, fx [Raw] 1745, fx [Raw] 1002, fx [Raw] 3, fx [Raw] -397, fx [Raw] -820, fx [Raw] 1340})) := refl
def Pass : Type := quot (cocell {query : Capture, key : Capture, score : Pairs, mass : Probabilities, residual : Capture, gated : Channels, result : End}) by Depth 1
def checkpoints : Pass := pack Pass {query => redQuery, key => redKey, score => redScores, mass => redMass, residual => redResidual, gated => redProduct, result => endAt redHidden redLogits}
def recorded : Pass := pack Pass {query => tensor [Capture] {fx [Raw] -157, fx [Raw] 1570, fx [Raw] -744, fx [Raw] 923}, key => tensor [Capture] {fx [Raw] 749, fx [Raw] 1195, fx [Raw] -167, fx [Raw] 351}, score => tensor [Pairs] {fx [Raw] -280, fx [Raw] 539}, mass => tensor [Probabilities] {fx [Raw] 821, fx [Raw] 1226}, residual => tensor [Capture] {fx [Raw] 2070, fx [Raw] 587, fx [Raw] -715, fx [Raw] 645}, gated => tensor [Channels] {fx [Raw] 120, fx [Raw] 23, fx [Raw] 6, fx [Raw] -20, fx [Raw] -79, fx [Raw] -91, fx [Raw] -112, fx [Raw] 274}, result => endAt (tensor [Capture] {fx [Raw] 2118, fx [Raw] 632, fx [Raw] -791, fx [Raw] 700}) (tensor [Prediction] {fx [Raw] -432, fx [Raw] 1780, fx [Raw] 1158, fx [Raw] 1946, fx [Raw] 1453, fx [Raw] -1595, fx [Raw] -1859, fx [Raw] 164})}
def test fullPass : Path Pass checkpoints recorded := refl
def test changedPrefix : Path End (endAt alternateHidden alternateLogits) (endAt (tensor [Capture] {fx [Raw] 2065, fx [Raw] 615, fx [Raw] -873, fx [Raw] 620}) (tensor [Prediction] {fx [Raw] -437, fx [Raw] 1816, fx [Raw] 1120, fx [Raw] 1954, fx [Raw] 1479, fx [Raw] -1619, fx [Raw] -1892, fx [Raw] 112})) := refl
def Judgments : Type := quot (cocell {warmA : Verdict, warmB : Verdict, coolA : Verdict, coolB : Verdict}) by Depth 1
def target : Judgments := pack Judgments {warmA => make Verdict positive, warmB => make Verdict positive, coolA => make Verdict negative, coolB => make Verdict negative}
def Report : Type := quot (cocell {weights : Capture, values : StimulusScores, threshold : Raw, labels : Judgments, accuracy : Raw}) by Depth 1
def Reports : Type := quot (cocell {difference : Report, firstPower : Capture, component : Report}) by Depth 1
def actualMean : Report := pack Report {weights => delta, values => scores, threshold => cut, labels => pack Judgments {warmA => redLabel, warmB => goldLabel, coolA => blueLabel, coolB => inkLabel}, accuracy => accuracy}
def actualPC : Report := pack Report {weights => axis, values => pcScores, threshold => pcCut, labels => pack Judgments {warmA => redPC, warmB => goldPC, coolA => bluePC, coolB => inkPC}, accuracy => pcAccuracy}
def expectedMean : Report := pack Report {weights => tensor [Capture] {fx [Raw] 3169, fx [Raw] 1610, fx [Raw] -1264, fx [Raw] 1246}, values => tensor [StimulusScores] {fx [Raw] 4688, fx [Raw] 4340, fx [Raw] -2988, fx [Raw] -3397}, threshold => fx [Raw] 661, labels => target, accuracy => fx [Raw] 2048}
def expectedPC : Report := pack Report {weights => tensor [Capture] {fx [Raw] 1639, fx [Raw] 820, fx [Raw] -649, fx [Raw] 644}, values => tensor [StimulusScores] {fx [Raw] 2419, fx [Raw] 2237, fx [Raw] -1538, fx [Raw] -1752}, threshold => fx [Raw] 342, labels => target, accuracy => fx [Raw] 2048}
def test reading : Path Reports (pack Reports {difference => actualMean, firstPower => stepOne, component => actualPC}) (pack Reports {difference => expectedMean, firstPower => tensor [Capture] {fx [Raw] 1645, fx [Raw] 808, fx [Raw] -648, fx [Raw] 643}, component => expectedPC}) := refl
