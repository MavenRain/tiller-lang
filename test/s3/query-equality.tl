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
def duplicate : Table := tabulate (fun (i : Fin3) => g (s (s (s i))))
def extension : Path Table v duplicate := refl
def congruence : (i : Fin3) -> Path Bool (at v i) (at duplicate i) := fun (i : Fin3) => refl
def replay : (h : Bool -> Fin3) -> (x : Bool) -> Path Bool (at v (h x)) (g (h x)) := fun (h : Bool -> Fin3) => fun (x : Bool) => refl
