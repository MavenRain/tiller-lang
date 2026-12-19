def Bits : Type := Tensor [2, 4] "F32"
def input : Bits := weights "blk.0.f32"
def same : Path Bits input (weights "blk.0.f32") := refl
