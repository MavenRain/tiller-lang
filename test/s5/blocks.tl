def F : Type := Fx [16, 8]
def V : Type := Tensor [32, 2] F
def q : Tensor [32, 2] "Q8_0" := weights "blk.0.q8"
def decoded : V := dequant [F] q
def expected : V := tensor [V] {fx [F] -64, fx [F] -64, fx [F] -63, fx [F] -62, fx [F] -50, fx [F] -50, fx [F] -32, fx [F] -16, fx [F] -8, fx [F] -8, fx [F] -4, fx [F] -4, fx [F] -2, fx [F] -2, fx [F] -1, fx [F] 0, fx [F] 0, fx [F] 0, fx [F] 1, fx [F] 2, fx [F] 2, fx [F] 2, fx [F] 4, fx [F] 4, fx [F] 8, fx [F] 8, fx [F] 16, fx [F] 16, fx [F] 32, fx [F] 32, fx [F] 63, fx [F] 64, fx [F] 1024, fx [F] 1016, fx [F] 1008, fx [F] 1000, fx [F] 800, fx [F] 792, fx [F] 512, fx [F] 264, fx [F] 136, fx [F] 120, fx [F] 72, fx [F] 56, fx [F] 40, fx [F] 24, fx [F] 16, fx [F] 8, fx [F] 0, fx [F] -8, fx [F] -16, fx [F] -24, fx [F] -32, fx [F] -40, fx [F] -56, fx [F] -72, fx [F] -120, fx [F] -136, fx [F] -248, fx [F] -256, fx [F] -504, fx [F] -512, fx [F] -1008, fx [F] -1016}
def test blocks : Path V decoded expected := refl
