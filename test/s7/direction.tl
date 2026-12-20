-- Bind the emitted control tensor with the ordinary GGUF reader.
def Lane : Type := Fx [16, 11]
def Control : Type := Tensor [4] Lane
def stored : Tensor [4] "F32" := weights "direction.1"
def decoded : Control := dequant [Lane] stored
def test faithful : Path Control decoded (tensor [Control] {fx [Lane] 3190, fx [Lane] 1566, fx [Lane] -1559, fx [Lane] 899}) := refl
