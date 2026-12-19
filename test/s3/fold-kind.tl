def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Pair : Type := quot (cocell {fst : Bool, snd : Bool}) by Depth 1
def pair : Bool -> Bool -> Pair := fun (x : Bool) => fun (y : Bool) => pack Pair {fst => x, snd => y}
def fst : Pair -> Bool := observe Pair {fst}
def snd : Pair -> Bool := observe Pair {snd}
def bad : Pair -> Bool := fold Pair Bool {fst => f, snd => t}
