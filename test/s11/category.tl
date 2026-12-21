-- Check the swap on the defined category from test/s3/tw2.tl before adding twisted paths.
def switchEnd : Obj -> Obj := fold Obj Obj {lo => make Obj hi, middle => make Obj middle, hi => make Obj lo}
def switchLeg : Arrow -> Arrow := fold Arrow Arrow {ll => make Arrow rr, mm => make Arrow mm, rr => make Arrow ll, lm => make Arrow rm, rm => make Arrow lm}
def endTwice : (x : Obj) -> Path Obj (switchEnd (switchEnd x)) x := fun (x : Obj) => refl
def legTwice : (u : Arrow) -> Path Arrow (switchLeg (switchLeg u)) u := fun (u : Arrow) => refl
def View : Type := quot (cocell {left : Arrow, right : Arrow, center : Obj}) by Depth 1
def swapped : View := pack View {left => switchLeg (make Arrow lm), right => switchLeg (make Arrow rm), center => switchEnd (make Obj middle)}
def test span : Path View swapped (pack View {left => make Arrow rm, right => make Arrow lm, center => make Obj middle}) := refl
