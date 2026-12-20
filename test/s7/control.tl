-- Use an exact unit direction and distinguish rows from columns.
def u : Vec := tensor [Vec] {zero, one, zero, zero}
def h : Vec := tensor [Vec] {one, fx [F] 4096, neg one, fx [F] 6144}
def residual : Vec := tensor [Vec] {one, zero, neg one, fx [F] 6144}
def noDirection : Vec := tensor [Vec] {zero, zero, zero, zero}
def added : Vec := inject h u (neg one)
def onPositive : Vec := positiveOnly h u u (neg one)
def onNegative : Vec := positiveOnly h (scale u (neg one)) u (neg one)
def onTie : Vec := positiveOnly residual u u (neg one)
def along : Vec := project h u
def removed : Vec := ablate h u
def Signs : Type := quot (cocell {sum : Vec, positive : Vec, negative : Vec, tie : Vec}) by Depth 1
def test signs : Path Signs (pack Signs {sum => added, positive => onPositive, negative => onNegative, tie => onTie}) (pack Signs {sum => tensor [Vec] {one, one, neg one, fx [F] 6144}, positive => added, negative => h, tie => residual}) := refl
def Split : Type := quot (cocell {parallel : Vec, normal : Vec}) by Depth 1
def test split : Path Split (pack Split {parallel => along, normal => removed}) (pack Split {parallel => tensor [Vec] {zero, fx [F] 4096, zero, zero}, normal => residual}) := refl
def w : Square := cloud h residual u (scale u (neg one))
def without : Square := orthogonalise w u
def test orientation : Path Square without (cloud h noDirection u (scale u (neg one))) := refl
def EmptyEffect : Type := quot (cocell {activation : Vec, projected : Vec, ablated : Vec, weights : Square}) by Depth 1
def test vanishing : Path EmptyEffect (pack EmptyEffect {activation => inject h noDirection one, projected => project h noDirection, ablated => ablate h noDirection, weights => orthogonalise w noDirection}) (pack EmptyEffect {activation => h, projected => noDirection, ablated => h, weights => w}) := refl
def limits : Vec := tensor [Vec] {fx [F] 32767, fx [F] -32768, fx [F] 1, fx [F] -3}
def clipped : Vec := inject limits (tensor [Vec] {one, neg one, fx [F] 1, fx [F] -3}) (half one)
def test saturate : Path Vec clipped (tensor [Vec] {fx [F] 32767, fx [F] -32768, fx [F] 1, fx [F] -5}) := refl
