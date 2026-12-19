def F : Type := Fx [16, 8]
def add : F -> F -> F := fxAdd [F]
def sub : F -> F -> F := fxSub [F]
def neg : F -> F := fxNeg [F]
def mul : F -> F -> F := fxMul [F]
def high : F -> F -> F := fxMax [F]
def top : F := fx [F] 32767
def bottom : F := fx [F] -32768
def Extrema : Type := quot (cocell {sum : F, diff : F, inverse : F, square : F, product : F, greater : F, smaller : F}) by Depth 1
def clamps : Path Extrema (pack Extrema {sum => add top top, diff => sub bottom top, inverse => neg bottom, square => mul bottom bottom, product => mul top bottom, greater => high top bottom, smaller => high bottom bottom}) (pack Extrema {sum => top, diff => bottom, inverse => top, square => top, product => bottom, greater => top, smaller => bottom}) := refl
def Trials : Type := quot (cocell {sum : F, diff : F, inverse : F, product : F, greater : F}) by Depth 1
def a : F := fx [F] -384
def b : F := fx [F] 160
def test mixed : Path Trials (pack Trials {sum => add a b, diff => sub a b, inverse => neg a, product => mul a b, greater => high a b}) (pack Trials {sum => fx [F] -224, diff => fx [F] -544, inverse => fx [F] 384, product => fx [F] -240, greater => b}) := refl
def cancel : (x : F) -> Path F (sub x x) (fx [F] 0) := fun (x : F) => refl
def shifted : F -> F := fun (x : F) => add (mul x b) a
def application : Path F (shifted a) (fx [F] -624) := refl
