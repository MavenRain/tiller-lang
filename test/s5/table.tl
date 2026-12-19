def F : Type := Fx [12, 2]
def Key : Type := quot (cell {left, middle, right}) by Tags
def values : Key -> F := fold Key F {left => fx [F] -9, middle => fx [F] 1, right => fx [F] 11}
def Table : Type := quot (cocell {at : Key -> F}) by Depth 1
def tabulate : (Key -> F) -> Table := fun (h : Key -> F) => pack Table {at => h}
def at : Table -> Key -> F := observe Table {at}
def beta : (h : Key -> F) -> (i : Key) -> Path F (at (tabulate h) i) (h i) := fun (h : Key -> F) => fun (i : Key) => refl
def lookup : Table -> F -> F := fxLookup [Table] -4 4
def read : F -> F := lookup (tabulate values)
def Samples : Type := quot (cocell {below : F, start : F, near : F, next : F, mid : F, end : F, above : F}) by Depth 1
def test clamps : Path Samples (pack Samples {below => read (fx [F] -2048), start => read (fx [F] -4), near => read (fx [F] -1), next => read (fx [F] 0), mid => read (fx [F] 3), end => read (fx [F] 4), above => read (fx [F] 2047)}) (pack Samples {below => fx [F] -9, start => fx [F] -9, near => fx [F] -9, next => fx [F] 1, mid => fx [F] 1, end => fx [F] 11, above => fx [F] 11}) := refl
def last : (t : Table) -> Path F (lookup t (fx [F] 8)) (at t (make Key right)) := fun (t : Table) => refl
def byIndex : Path Table (tabulate values) (pack Table {at => fun (i : Key) => at (tabulate values) i}) := refl
