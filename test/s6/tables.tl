-- The same numeric layout as the model, including the very ends of its range.
def Lane : Type := Fx [16, 11]
def Mass : Type := Tensor [2] Lane
def Hidden : Type := Tensor [4] Lane
def minimum : Lane := fx [Lane] -32768
def maximum : Lane := fx [Lane] 32767
def both : Mass := softmax2 (fx [Lane] 2000) (fx [Lane] 2000)
def test uniform : Path Mass both (tensor [Mass] {fx [Lane] 1024, fx [Lane] 1024}) := refl
def Endpoints : Type := quot (cocell {below : Lane, above : Lane}) by Depth 1
def test clampExp : Path Endpoints (pack Endpoints {below => expNeg minimum, above => expNeg maximum}) (pack Endpoints {below => fx [Lane] 38, above => fx [Lane] 2048}) := refl
def nothing : Hidden := tensor [Hidden] {fx [Lane] 0, fx [Lane] 0, fx [Lane] 0, fx [Lane] 0}
def test zeroRms : (gain : Hidden) -> Path Hidden (rms gain nothing) nothing := fun (gain : Hidden) => refl
def sample : Hidden := tensor [Hidden] {fx [Lane] 2048, fx [Lane] 0, fx [Lane] 2048, fx [Lane] 0}
def test frequencies : Path Hidden (rotate sample) (tensor [Hidden] {fx [Lane] 1107, fx [Lane] 1723, fx [Lane] 2048, fx [Lane] 20}) := refl
def test zeroSilu : Path Lane (silu (fx [Lane] 0)) (fx [Lane] 0) := refl
