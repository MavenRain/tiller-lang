-- Neutral offsets must compute on a lane before the input is known.
def Sample : Type := Fx [16, 11]
def Offsets : Type := Tensor [3] Sample
def nilOffset : Sample := fx [Sample] 0
def test neutralOffsets : (x : Sample) -> Path Offsets (tensor [Offsets] {(fxAdd [Sample]) nilOffset x, (fxAdd [Sample]) x nilOffset, (fxSub [Sample]) x nilOffset}) (tensor [Offsets] {x, x, x}) := fun (x : Sample) => refl
