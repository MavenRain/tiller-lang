def Scale : Type := Fx [16, 8]
def Row : Type := Tensor [2, 4] Scale
def Input : Type := Tensor [2, 4] "F32"
def raw : Input := weights "blk.0.f32"
def decoded : Row := dequant [Scale] raw
def alias : Row := decoded
def sample : Row -> Scale := fun (v : Row) => (tensorAt [Row]) v (coord [2] 1) (coord [4] 0)
def score : Scale := sample alias
def test fixed : Path Scale score (fx [Scale] 384) := refl
def contract directly : Path Scale (sample (dequant [Scale] raw)) score := refl
def proof inType : Path Row (dequant [Scale] raw) decoded := refl
def unrelated : Type := quot (cell {a, b}) by Tags
