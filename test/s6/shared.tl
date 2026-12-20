def Gain : Type := Fx [16, 0]
def Range : Type := Tensor [3] Gain
def twice : Gain -> Gain := fun (x : Gain) => (fxAdd [Gain]) x x
def four : Gain -> Gain := fun (x : Gain) => twice (twice (twice (twice x)))
def boost : Gain -> Gain := fun (x : Gain) => four (four (four (four x)))
def scope : Gain -> Gain -> Range := fun (p : Gain) => fun (q : Gain) => tensor [Range] {boost p, boost q, boost ((fxAdd [Gain]) p q)}
def test separate : Path Range (scope (fx [Gain] 1) (fx [Gain] -1)) (tensor [Range] {fx [Gain] 32767, fx [Gain] -32768, fx [Gain] 0}) := refl
def test reverse : Path Range (scope (fx [Gain] -1) (fx [Gain] 1)) (tensor [Range] {fx [Gain] -32768, fx [Gain] 32767, fx [Gain] 0}) := refl
