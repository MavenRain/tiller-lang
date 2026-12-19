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
def bad : Table -> Bool := fun (v : Table) => at v t
