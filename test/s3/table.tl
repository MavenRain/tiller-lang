def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Fin3 : Type := quot (cell {zero => 0, succ arity 1 => 1}) by Cyclic 3
def z : Fin3 := make Fin3 zero
def s : Fin3 -> Fin3 := make Fin3 succ
def top : Fin3 := s (s z)
def Table : Type := quot (cocell {at : Fin3 -> Bool}) by Depth 1
def tabulate : (Fin3 -> Bool) -> Table := fun (g : Fin3 -> Bool) => pack Table {at => g}
def at : Table -> Fin3 -> Bool := observe Table {at}
def beta : (g : Fin3 -> Bool) -> (i : Fin3) -> Path Bool (at (tabulate g) i) (g i) := fun (g : Fin3 -> Bool) => fun (i : Fin3) => refl
def Z : Type := quot (cell {n, y, m}) by Tags
def idx : Fin3 -> Z := fold Fin3 Z {zero => make Z n, succ => fun (k : Z) => (multiply Z) k (make Z y)}
def test : Z -> Bool := fold Z Bool {n => f, y => f, m => t}
def g : Fin3 -> Bool := fun (i : Fin3) => test (idx i)
def v : Table := tabulate g
def Pair : Type := quot (cocell {fst : Bool, snd : Bool}) by Depth 1
def pair : Bool -> Bool -> Pair := fun (x : Bool) => fun (y : Bool) => pack Pair {fst => x, snd => y}
def fst : Pair -> Bool := observe Pair {fst}
def snd : Pair -> Bool := observe Pair {snd}
def limit : Path Pair (pair (at v z) (at v top)) (pair f t) := refl
def ext : Path Table v (tabulate (fun (i : Fin3) => at v i)) := refl
