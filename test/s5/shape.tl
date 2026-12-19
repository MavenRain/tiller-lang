def F : Type := Fx [16, 4]
def Matrix : Type := Tensor [2, 3] F
def X : Type := Axis [2]
def Y : Type := Axis [3]
def sample : Matrix -> X -> Y -> F := tensorAt [Matrix]
def fill : F -> Matrix := fun (x : F) => tensor [Matrix] {x, fx [F] 1, fx [F] 2, fx [F] 3, fx [F] 4, x}
def read : Matrix -> F := fun (v : Matrix) => sample v (coord [2] 1) (coord [3] 2)
def last : (x : F) -> Path F (read (fill x)) x := fun (x : F) => refl
def m : Matrix := fill (fx [F] -1)
def Pair : Type := quot (cocell {across : F, down : F}) by Depth 1
def layout : Path Pair (pack Pair {across => sample m (coord [2] 1) (coord [3] 0), down => sample m (coord [2] 0) (coord [3] 1)}) (pack Pair {across => fx [F] 1, down => fx [F] 2}) := refl
def project : X -> F := fun (i : X) => sample m i (coord [3] 1)
def dynamic : Path F (project (coord [2] 1)) (fx [F] 3) := refl
def family : I -> Type := fun (i : I) => Matrix
def proof constant : PathP family (transport family m) m := refl
def Cube : Type := Tensor [1, 1, 2, 1] F
def cube : Cube := tensor [Cube] {fx [F] -8, fx [F] 8}
def fourth : Path F ((tensorAt [Cube]) cube (coord [1] 0) (coord [1] 0) (coord [2] 1) (coord [1] 0)) (fx [F] 8) := refl
