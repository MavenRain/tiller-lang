def F : Type := Fx [16, 8]
def A : Type := Tensor [2, 4] F
def B : Type := Tensor [2, 3] F
def C : Type := Tensor [6] F
def Raw : Type := Tensor [2, 4] "F32"
def single : Raw := weights "blk.0.f32"
def half : Tensor [2, 3] "F16" := weights "blk.0.f16"
def brain : Tensor [6] "BF16" := weights "blk.0.bf16"
def decode : Raw -> A := fun (w : Raw) => dequant [F] w
def Results : Type := quot (cocell {single : A, half : B, brain : C}) by Depth 1
def actual : Results := pack Results {single => decode single, half => dequant [F] half, brain => dequant [F] brain}
def expected : Results := pack Results {single => tensor [A] {fx [F] 0, fx [F] 384, fx [F] -576, fx [F] 0, fx [F] 2, fx [F] -2, fx [F] 32767, fx [F] 0}, half => tensor [B] {fx [F] 0, fx [F] 256, fx [F] -384, fx [F] 32767, fx [F] -32768, fx [F] 1}, brain => tensor [C] {fx [F] 256, fx [F] -128, fx [F] 0, fx [F] -2, fx [F] 32767, fx [F] 0}}
def test exact : Path Results actual expected := refl
def S : Type := Fx [16, 15]
def fine : Type := Tensor [2, 3] S
def subnormal : Path fine (dequant [S] half) (tensor [fine] {fx [S] 0, fx [S] 32767, fx [S] -32768, fx [S] 32767, fx [S] -32768, fx [S] 160}) := refl
