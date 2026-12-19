def Bool : Type := quot (cell {no, yes}) by Tags
def Key : Type := quot (cell {origin => 0, inc arity 1 => 1}) by Cyclic 8
def z : Key := make Key origin
def Table : Type := quot (cocell {at : Key -> Bool}) by Depth 1
def tabulate : (Key -> Bool) -> Table := fun (g : Key -> Bool) => pack Table {at => g}
def at : Table -> Key -> Bool := observe Table {at}
def rebuild : Table -> Table := fun (v : Table) => tabulate (fun (i : Key) => at v i)
def eta : (v : Table) -> Path Table (rebuild v) v := fun (v : Table) => refl
def sub : (F : Table -> Type) -> (v : Table) -> (p : F v) -> Path (F (rebuild v)) p p := fun (F : Table -> Type) => fun (v : Table) => fun (p : F v) => refl
def neutral : (g : Bool -> Table) -> (x : Bool) -> Path Table (g x) (rebuild (g x)) := fun (g : Bool -> Table) => fun (x : Bool) => refl
