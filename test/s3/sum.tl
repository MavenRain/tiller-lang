def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Fin3 : Type := quot (cell {zero => 0, succ arity 1 => 1}) by Cyclic 3
def z : Fin3 := make Fin3 zero
def s : Fin3 -> Fin3 := make Fin3 succ
def top : Fin3 := s (s z)
def Sum : Type := quot (cell {inl : Bool, inr : Fin3}) by Tags
def inl : Bool -> Sum := make Sum inl
def inr : Fin3 -> Sum := make Sum inr
def left : Sum -> Bool := fold Sum Bool {inl => fun (x : Bool) => x, inr => fun (i : Fin3) => f}
def right : Sum -> Fin3 := fold Sum Fin3 {inl => fun (x : Bool) => z, inr => fun (i : Fin3) => i}
def Parts : Type := quot (cocell {flag : Bool, index : Fin3, other : Fin3}) by Depth 1
def parts : (x : Bool) -> (i : Fin3) -> Path Parts (pack Parts {flag => left (inl x), index => right (inr i), other => right (inl x)}) (pack Parts {flag => x, index => i, other => z}) := fun (x : Bool) => fun (i : Fin3) => refl
def closed : Path Parts (pack Parts {flag => left (inl t), index => right (inr top), other => right (inr z)}) (pack Parts {flag => t, index => top, other => z}) := refl
