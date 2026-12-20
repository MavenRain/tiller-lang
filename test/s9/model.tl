def F : Type := Fx [16, 8]
def Stored : Type := Tensor [2, 4] "F32"
def Matrix : Type := Tensor [2, 4] F
def block : Stored := weights "blk.0.f32"
def decoded : Matrix := dequant [F] block
def read : Axis [2] -> Axis [4] -> F := (tensorAt [Matrix]) decoded
def x : F := read (coord [2] 1) (coord [4] 0)
def y : F := read (coord [2] 0) (coord [4] 1)
def product : F := (fxMul [F]) x y
def score : F := (fxDiv [F] -2) ((fxAdd [F]) product x)
def Decision : Type := quot (cell {off, on}) by Tags
def vote : Decision := (fxLt [F, Decision]) score x
def Reading : Type := quot (cocell {features : Matrix, dot : F, margin : F, label : Decision}) by Depth 1
def test exact : Path Reading (pack Reading {features => decoded, dot => product, margin => score, label => vote}) (pack Reading {features => tensor [Matrix] {fx [F] 0, fx [F] 384, fx [F] -576, fx [F] 0, fx [F] 2, fx [F] -2, fx [F] 32767, fx [F] 0}, dot => fx [F] -864, margin => fx [F] 240, label => make Decision on}) := refl
