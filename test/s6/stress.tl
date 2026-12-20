def Layout : Type := Fx [16, 11]
def Feature : Type := Tensor [4] Layout
def Distribution : Type := Tensor [2] Layout
def x4 : Feature := tensor [Feature] {fx [Layout] 8192, fx [Layout] 8192, fx [Layout] 8192, fx [Layout] 8192}
def x2 : Feature := tensor [Feature] {fx [Layout] 4096, fx [Layout] 4096, fx [Layout] 4096, fx [Layout] 4096}
def test saturated : Path Layout (dot x4 x2) (fx [Layout] 32767) := refl
def test clipped : Path Distribution (softmax2 (fx [Layout] -32768) (fx [Layout] 0)) (tensor [Distribution] {fx [Layout] 37, fx [Layout] 2011}) := refl
