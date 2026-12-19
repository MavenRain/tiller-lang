def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Key : Type := quot (cell {start => 0, step arity 1 => 1}) by Cyclic 8
def z : Key := make Key start
def s : Key -> Key := make Key step
def Table : Type := quot (cocell {at : Key -> Bool}) by Depth 1
def get : Table -> Key -> Bool := observe Table {at}
def tabulate : (Key -> Bool) -> Table := fun (g : Key -> Bool) => pack Table {at => g}
def all : Table := tabulate (fun (i : Key) => t)
def max : Key := s (s (s (s (s (s (s z))))))
def Pair : Type := quot (cocell {fst : Bool, snd : Bool}) by Depth 1
def pair : Bool -> Bool -> Pair := fun (x : Bool) => fun (y : Bool) => pack Pair {fst => x, snd => y}
def fst : Pair -> Bool := observe Pair {fst}
def snd : Pair -> Bool := observe Pair {snd}
def bounds : Path Pair (pair (get all z) (get all max)) (pair t t) := refl
def Wide : Type := quot (cell {empty => 0, prev arity 1 => 31}) by Cyclic 32
def empty : Wide := make Wide empty
def prev : Wide -> Wide := make Wide prev
def shift : Wide -> Wide := context Wide 31 1
def edge : (x : Wide) -> Path Wide (shift (prev x)) (prev x) := fun (x : Wide) => refl
