def F : Type := Fx [8, 3]
def V : Type := Tensor [1] F
def Y : Type := Tensor [2] F
def Table : Type := quot (cocell {sample : Axis [1] -> F}) by Depth 1
def tab : F -> Table := fun (x : F) => pack Table {sample => fun (i : Axis [1]) => x}
def lookup : Table -> Table -> F -> F := fxLookupD [Table] 0 1
def read : Table -> V -> F := fun (t : Table) => fun (v : V) => lookup (tab (fx [F] 1)) t ((tensorAt [V]) v (coord [1] 0))
def two : V -> Y := fun (v : V) => tensor [Y] {read (tab (fx [F] 8)) v, read (tab (fx [F] -4)) v}
def back : V -> Y -> V := grad [V] two
def seed : Y := tensor [Y] {fx [F] 24, fx [F] 16}
def point : V := tensor [V] {fx [F] 0}
def test slopes : Path V (back point seed) (tensor [V] {fx [F] 16}) := refl
def test above : Path V (back (tensor [V] {fx [F] 1}) seed) point := refl
