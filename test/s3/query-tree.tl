def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def id : Bool -> Bool := fun (x : Bool) => x
def neg : Bool -> Bool := fold Bool Bool {no => t, yes => f}
def Test : Type := quot (cocell {get : Bool -> Bool}) by Depth 2
def answer : Bool -> Bool -> Bool := fun (x : Bool) => fun (i : Bool) => i
def transition : Bool -> Bool -> Bool := fun (x : Bool) => fun (i : Bool) => neg x
def view : Bool -> Test := unfold Test Bool {get => answer} {get => transition}
def read : Test -> Bool -> Bool -> Bool := observe Test {get, get}
def Pair : Type := quot (cocell {fst : Bool, snd : Bool}) by Depth 1
def pair : Bool -> Bool -> Pair := fun (x : Bool) => fun (y : Bool) => pack Pair {fst => x, snd => y}
def fst : Pair -> Bool := observe Pair {fst}
def snd : Pair -> Bool := observe Pair {snd}
def nested : Path Pair (pair (read (view f) t f) (read (view t) f t)) (pair f t) := refl
def open : (i : Bool) -> (j : Bool) -> Path Bool (read (view f) i j) j := fun (i : Bool) => fun (j : Bool) => refl
