def input : Tensor [2, 4] "F32" := weights "blk.0.f32"
def bad : Path (Tensor [2, 4] "F32") (weights "blk.0.other") input := refl
