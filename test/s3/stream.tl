def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def neg : Bool -> Bool := fold Bool Bool {no => t, yes => f}
def id : Bool -> Bool := fun (x : Bool) => x
def Stream : Type := quot (cocell {bit : Bool, alias : Bool} where {bit = alias}) by Depth 2
def alt : Bool -> Stream := unfold Stream Bool {bit => id, alias => id} {bit => neg, alias => neg}
def first : Stream -> Bool := observe Stream {bit}
def next : Stream -> Bool := observe Stream {alias, bit}
def Pair : Type := quot (cocell {fst : Bool, snd : Bool}) by Depth 1
def pair : Bool -> Bool -> Pair := fun (x : Bool) => fun (y : Bool) => pack Pair {fst => x, snd => y}
def fst : Pair -> Bool := observe Pair {fst}
def snd : Pair -> Bool := observe Pair {snd}
def trace : (x : Bool) -> Path Pair (pair (first (alt x)) (next (alt x))) (pair x (neg x)) := fun (x : Bool) => refl
def closed : Path Pair (pair (first (alt f)) (next (alt f))) (pair f t) := refl
def Alias : Type := quot (cocell {a : Bool, b : Bool} where {a = b}) by Depth 1
def read : Alias -> Bool := observe Alias {b}
def sharing : (x : Bool) -> Path Bool (read (pack Alias {a => x, b => x})) x := fun (x : Bool) => refl
