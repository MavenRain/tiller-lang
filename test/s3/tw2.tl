-- Intervals [a,b] of 0 <= 1. An arrow includes its source interval in its target.
def Obj : Type := quot (cell {lo, middle, hi}) by Tags
def l : Obj := make Obj lo
def m : Obj := make Obj middle
def r : Obj := make Obj hi
def Arrow : Type := quot (cell {ll, mm, rr, lm, rm}) by Tags
def a : Arrow := make Arrow ll
def b : Arrow := make Arrow mm
def c : Arrow := make Arrow rr
def f : Arrow := make Arrow lm
def g : Arrow := make Arrow rm
def src : Arrow -> Obj := fold Arrow Obj {ll => l, mm => m, rr => r, lm => l, rm => r}
def dst : Arrow -> Obj := fold Arrow Obj {ll => l, mm => m, rr => r, lm => m, rm => m}
def ident : Obj -> Arrow := fold Obj Arrow {lo => a, middle => b, hi => c}
def Ends : Type := quot (cocell {left : Obj, fromL : Obj, right : Obj, fromR : Obj}) by Depth 1
def endpoints : Path Ends (pack Ends {left => src f, fromL => dst f, right => src g, fromR => dst g}) (pack Ends {left => l, fromL => m, right => r, fromR => m}) := refl
def Span : Type := quot (cocell {source : Obj, target : Obj}) by Depth 1
def ids : Path Span (pack Span {source => src (ident m), target => dst (ident m)}) (pack Span {source => m, target => m}) := refl
-- A total decision returns either a composite or the noncomposable case.
-- Adjoin a global unit (0) and send noncomposable pairs to the zero (1).
-- The generated carrier omits the global unit. Products run left to right.
monoid Composition := {0 1 2 3 4 5 6, 1 1 1 1 1 1 1, 2 1 2 1 1 5 1, 3 1 1 3 1 1 1, 4 1 1 1 4 1 6, 5 1 1 5 1 1 1, 6 1 1 6 1 1 1}
def Composite : Type := quot (cell {absent => 1, arrow : Arrow => 2 3 4 5 6}) by Composition
def none : Composite := make Composite absent
def some : Arrow -> Composite := make Composite arrow
def fromL : Arrow -> Composite := fold Arrow Composite {ll => some a, mm => none, rr => none, lm => some f, rm => none}
def fromM : Arrow -> Composite := fold Arrow Composite {ll => none, mm => some b, rr => none, lm => none, rm => none}
def fromR : Arrow -> Composite := fold Arrow Composite {ll => none, mm => none, rr => some c, lm => none, rm => some g}
def afterF : Arrow -> Composite := fold Arrow Composite {ll => none, mm => some f, rr => none, lm => none, rm => none}
def afterG : Arrow -> Composite := fold Arrow Composite {ll => none, mm => some g, rr => none, lm => none, rm => none}
def Law : Type := quot (cocell {leftUnit : Composite, rightUnit : Composite, rejected : Composite}) by Depth 1
def left : Path Law (pack Law {leftUnit => fromL f, rightUnit => afterF b, rejected => afterF g}) (pack Law {leftUnit => some f, rightUnit => some f, rejected => none}) := refl
def right : Path Law (pack Law {leftUnit => fromR g, rightUnit => afterG b, rejected => afterG f}) (pack Law {leftUnit => some g, rightUnit => some g, rejected => none}) := refl
def center : Path Composite (fromM b) (some b) := refl
def sequence : Composite -> Composite -> Composite := multiply Composite
def compose : Arrow -> Arrow -> Composite := fun (x : Arrow) => fun (y : Arrow) => sequence (some x) (some y)
def Units : Type := quot (cocell {pre : Composite, post : Composite}) by Depth 1
def units : (x : Arrow) -> Path Units (pack Units {pre => compose (ident (src x)) x, post => compose x (ident (dst x))}) (pack Units {pre => some x, post => some x}) := fun (x : Arrow) => refl
def associative : (x : Arrow) -> (y : Arrow) -> (z : Arrow) -> Path Composite (sequence (compose x y) (some z)) (sequence (some x) (compose y z)) := fun (x : Arrow) => fun (y : Arrow) => fun (z : Arrow) => refl
