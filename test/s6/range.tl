-- Repeated extreme states have their own mean, with zero covariance.
def highState : Vec := tensor [Vec] {fx [F] 16384, fx [F] 24576, fx [F] 32767, fx [F] -32768}
def noDirection : Vec := tensor [Vec] {zero, zero, zero, zero}
def Stable : Type := quot (cocell {component : Vec, center : Vec, pair : Vec}) by Depth 1
def stable : Stable := pack Stable {component => pca highState highState highState highState, center => average (cloud highState highState highState highState), pair => mean2 highState highState}
def test highConstant : Path Stable stable (pack Stable {component => noDirection, center => highState, pair => highState}) := refl
-- Keep single-tick contrasts, positive and negative ties and a 1-to-3 mixture.
def nearState : Vec := tensor [Vec] {fx [F] 16385, fx [F] 20483, fx [F] 32766, fx [F] -32767}
def Means : Type := quot (cocell {pair : Vec, gap : Vec, center : Vec}) by Depth 1
def measures : Means := pack Means {pair => mean2 highState nearState, gap => meanDifference highState highState nearState nearState, center => average (cloud highState nearState nearState nearState)}
def test nearRails : Path Means measures (pack Means {pair => tensor [Vec] {fx [F] 16384, fx [F] 22530, fx [F] 32766, fx [F] -32768}, gap => tensor [Vec] {fx [F] -1, fx [F] 4093, fx [F] 1, fx [F] -1}, center => tensor [Vec] {fx [F] 16385, fx [F] 21506, fx [F] 32766, fx [F] -32767}}) := refl
-- Ties across the three internal boundaries and between opposite extremes.
def belowBand : Vec := tensor [Vec] {fx [F] -16385, fx [F] -1, fx [F] 16383, fx [F] -32768}
def aboveBand : Vec := tensor [Vec] {fx [F] -16384, zero, fx [F] 16384, fx [F] 32767}
def test crossed : Path Vec (average (cloud belowBand aboveBand aboveBand belowBand)) (tensor [Vec] {fx [F] -16384, zero, fx [F] 16384, zero}) := refl
