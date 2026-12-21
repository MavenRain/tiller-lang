-- A two-row matrix with three columns. Axis zero is contiguous in both layouts.
def F : Type := Fx [16, 8]
def Rows : Type := Tensor [3, 2] F
def Columns : Type := Tensor [2, 3] F
def row : Rows -> Axis [3] -> Axis [2] -> F := tensorAt [Rows]
def col : Columns -> Axis [2] -> Axis [3] -> F := tensorAt [Columns]
def byColumn : Rows -> Columns := fun (v : Rows) => tensor [Columns] {row v (coord [3] 0) (coord [2] 0), row v (coord [3] 0) (coord [2] 1), row v (coord [3] 1) (coord [2] 0), row v (coord [3] 1) (coord [2] 1), row v (coord [3] 2) (coord [2] 0), row v (coord [3] 2) (coord [2] 1)}
def byRow : Columns -> Rows := fun (v : Columns) => tensor [Rows] {col v (coord [2] 0) (coord [3] 0), col v (coord [2] 0) (coord [3] 1), col v (coord [2] 0) (coord [3] 2), col v (coord [2] 1) (coord [3] 0), col v (coord [2] 1) (coord [3] 1), col v (coord [2] 1) (coord [3] 2)}
def rowRoundTrip : (x : Rows) -> Path Rows (byRow (byColumn x)) x := fun (x : Rows) => refl
def columnRoundTrip : (x : Columns) -> Path Columns (byColumn (byRow x)) x := fun (x : Columns) => refl
def layout : Equiv [Rows, Columns] := equiv [Rows, Columns] byColumn byRow rowRoundTrip columnRoundTrip (fun (x : Rows) => refl)
def change : Path Type Rows Columns := ua [layout]
def reindex : Rows -> Columns := fun (x : Rows) => transport change x
def proof allRows : Path (Rows -> Columns) reindex byColumn := refl
def reading : Rows -> F := fun (v : Rows) => (fxSub [F]) (row v (coord [3] 2) (coord [2] 0)) (row v (coord [3] 0) (coord [2] 1))
def readColumns : Columns -> F := transport (fun (i : I) => change i -> F) reading
def preserves : (x : Rows) -> Path F (readColumns (reindex x)) (reading x) := fun (x : Rows) => refl
def matrix : Rows := tensor [Rows] {fx [F] 257, fx [F] -385, fx [F] 514, fx [F] -1027, fx [F] 1538, fx [F] 7}
def moved : Columns := reindex matrix
def recovered : Rows := (inverse [layout]) moved
def score : F := readColumns moved
def Observations : Type := quot (cocell {columns : Columns, rows : Rows, difference : F}) by Depth 1
def test order : Path Observations (pack Observations {columns => moved, rows => recovered, difference => score}) (pack Observations {columns => tensor [Columns] {fx [F] 257, fx [F] -1027, fx [F] -385, fx [F] 1538, fx [F] 514, fx [F] 7}, rows => matrix, difference => fx [F] 1541}) := refl
