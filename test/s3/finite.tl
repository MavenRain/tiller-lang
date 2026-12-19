def Fin3 : Type := quot (cell {zero => 0, succ arity 1 => 1}) by Cyclic 3
def z : Fin3 := make Fin3 zero
def s : Fin3 -> Fin3 := make Fin3 succ
def top : Fin3 := s (s z)
def Fin1 : Type := quot (cell {single => 0, next arity 1 => 0}) by Cyclic 1
def only : Fin1 := make Fin1 single
def next : Fin1 -> Fin1 := make Fin1 next
def Edges : Type := quot (cocell {first : Fin3, last : Fin3, one : Fin1}) by Depth 1
def bounds : Path Edges (pack Edges {first => s top, last => s (s (s top)), one => next only}) (pack Edges {first => z, last => top, one => only}) := refl
def sub : (P : Fin3 -> Type) -> (f : (x : Fin3) -> P x) -> Path (P z) (f (s top)) (f z) := fun (P : Fin3 -> Type) => fun (f : (x : Fin3) -> P x) => refl
