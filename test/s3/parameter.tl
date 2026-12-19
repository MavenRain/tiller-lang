def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Seen : Type := quot (cell {read : Bool => 1 1, empty => 0} where {read 0 = read 1}) by Cyclic 2
def see : Bool -> Seen := make Seen read
def empty : Seen := make Seen empty
def seen : Seen -> Bool := fold Seen Bool {empty => f, read => fun (x : Bool) => t}
def Pair : Type := quot (cocell {fst : Bool, snd : Bool}) by Depth 1
def pair : Bool -> Bool -> Pair := fun (x : Bool) => fun (y : Bool) => pack Pair {fst => x, snd => y}
def fst : Pair -> Bool := observe Pair {fst}
def snd : Pair -> Bool := observe Pair {snd}
def same : (x : Bool) -> Path Seen (see x) (see t) := fun (x : Bool) => refl
def discriminant : Path Pair (pair (seen empty) (seen (see f))) (pair f t) := refl
