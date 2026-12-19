def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Fin3 : Type := quot (cell {zero => 0, succ arity 1 => 1}) by Cyclic 3
def z : Fin3 := make Fin3 zero
def s : Fin3 -> Fin3 := make Fin3 succ
def top : Fin3 := s (s z)
def Bad : Type := quot (cocell {lookup : Fin3 -> Fin3, other : Fin3 -> Fin3}) by Depth 1
