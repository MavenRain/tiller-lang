def FirstStep : Type := quot (cocell {loss : Loss, gradient : Vec, next : Vec}) by Depth 1
def probeStart : FirstStep := pack FirstStep {loss => probeLoss blank, gradient => probeDerivative blank unitLoss, next => probeStep blank}
def test firstProbe : Path FirstStep probeStart (pack FirstStep {loss => loss (fx [F] 1420), gradient => tensor [Vec] {fx [F] -792, fx [F] -403, fx [F] 316, fx [F] -312}, next => tensor [Vec] {fx [F] 396, fx [F] 202, fx [F] -158, fx [F] 156}}) := refl
def Adaptation : Type := quot (cocell {baseline : Cloud, loss : Loss, gradient : Wide, next : Wide}) by Depth 1
def adaptStart : Adaptation := pack Adaptation {baseline => adjusted initialFactors, loss => representationLoss initialFactors, gradient => representationDerivative initialFactors unitLoss, next => adaptationStep initialFactors}
def firstChange : Vec := tensor [Vec] {fx [F] 283, fx [F] 145, fx [F] -110, fx [F] 110}
def test initialUpdate : Path Adaptation adaptStart (pack Adaptation {baseline => residuals, loss => loss (fx [F] 117), gradient => stack blank (scale firstChange (neg one)), next => stack initialA firstChange}) := refl
def proof zeroUpdate : (x : Vec) -> (u : Vec) -> Path Vec (rankOne (stack u blank) x) blank := fun (x : Vec) => fun (u : Vec) => refl
