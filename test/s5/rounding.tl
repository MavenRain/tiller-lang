def F : Type := Fx [8, 2]
def m : F -> F -> F := fxMul [F]
def half : F := fx [F] 2
def two : F -> F := fxDiv [F] 2
def minus : F -> F := fxDiv [F] -2
def Row : Type := quot (cocell {low : F, high : F, negLow : F, negHigh : F, below : F, above : F}) by Depth 1
def sample : (F -> F) -> Row := fun (f : F -> F) => pack Row {low => f (fx [F] 5), high => f (fx [F] 7), negLow => f (fx [F] -5), negHigh => f (fx [F] -7), below => f (fx [F] 4), above => f (fx [F] 8)}
def Pair : Type := quot (cocell {times : Row, divided : Row, negative : Row}) by Depth 1
def even : Row := pack Row {low => fx [F] 2, high => fx [F] 4, negLow => fx [F] -2, negHigh => fx [F] -4, below => fx [F] 2, above => fx [F] 4}
def test ties : Path Pair (pack Pair {times => sample (m half), divided => sample two, negative => sample minus}) (pack Pair {times => even, divided => even, negative => pack Row {low => fx [F] -2, high => fx [F] -4, negLow => fx [F] 2, negHigh => fx [F] 4, below => fx [F] -2, above => fx [F] -4}}) := refl
def quotient : F -> F := fxDiv [F] -1
def overflow : Path F (quotient (fx [F] -128)) (fx [F] 127) := refl
def I2 : Type := Fx [2, 0]
def smallest : Path I2 ((fxMul [I2]) (fx [I2] -2) (fx [I2] 1)) (fx [I2] -2) := refl
def Q : Type := Fx [16, 15]
def finest : Path Q ((fxMul [Q]) (fx [Q] -32768) (fx [Q] -32768)) (fx [Q] 32767) := refl
