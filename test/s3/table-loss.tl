def Bool : Type := quot (cell {no, yes}) by Tags
def Key : Type := quot (cell {origin => 0, inc arity 1 => 1}) by Cyclic 8
def z : Key := make Key origin
def Table : Type := quot (cocell {at : Key -> Bool}) by Depth 1
def tabulate : (Key -> Bool) -> Table := fun (g : Key -> Bool) => pack Table {at => g}
def at : Table -> Key -> Bool := observe Table {at}
def lose : Table -> Table := fun (v : Table) => tabulate (fun (i : Key) => at v z)
def lie : (v : Table) -> Path Table (lose v) v := fun (v : Table) => refl
