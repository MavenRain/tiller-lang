def Count : Type := quot (cell {zero => 0, next arity 1 => 1}) by Sat 2
def Residue : Type := quot (cell {zero => 0, next arity 1 => 1}) by Cyclic 3
def add : Count -> Count -> Count := multiply Count
def mix : Count -> Residue -> Count := fun (c : Count) => fun (r : Residue) => add c r
