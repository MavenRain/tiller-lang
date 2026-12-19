def Fin3 : Type := quot (cell {zero => 0, succ arity 1 => 1}) by Cyclic 3
def z : Fin3 := make Fin3 zero
def s : Fin3 -> Fin3 := make Fin3 succ
def top : Fin3 := s (s z)
def cycle : (i : Fin3) -> Path Fin3 (s (s (s i))) i := fun (i : Fin3) => refl
def dependent : (P : Fin3 -> Type) -> (i : Fin3) -> (x : P i) -> Path (P (s (s (s i)))) x x := fun (P : Fin3 -> Type) => fun (i : Fin3) => fun (x : P i) => refl
