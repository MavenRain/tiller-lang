def Slot : Type := Tensor [2, 4] "F32"
def pin : Path Slot (weights "blk.0.f32") (weights "blk.0.f32") := refl
def proof dependent : Path (Path Slot (weights "blk.0.f32") (weights "blk.0.f32")) pin pin := refl
