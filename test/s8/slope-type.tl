def F : Type := Fx [8, 3]
def T : Type := quot (cocell {value : Axis [2] -> F}) by Depth 1
def U : Type := quot (cocell {value : Axis [3] -> F}) by Depth 1
def values : T := pack T {value => fun (i : Axis [2]) => fx [F] 2}
def slopes : U := pack U {value => fun (i : Axis [3]) => fx [F] 1}
def bad : F -> F := (fxLookupD [T] 0 1) values slopes
