def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def neg : Bool -> Bool := fold Bool Bool {no => t, yes => f}
def id : Bool -> Bool := fun (x : Bool) => x
def Stream : Type := quot (cocell {bit : Bool, alias : Bool} where {bit = alias}) by Depth 2
def alt : Bool -> Stream := unfold Stream Bool {bit => id, alias => id} {bit => neg, alias => neg}
def first : Stream -> Bool := observe Stream {bit}
def next : Stream -> Bool := observe Stream {alias, bit}
def stable : Bool -> Stream := unfold Stream Bool {bit => id, alias => id} {bit => id, alias => id}
def bad : Path Stream (stable t) (alt t) := refl
