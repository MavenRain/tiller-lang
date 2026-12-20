def F : Type := Fx [4, 1]
def Tile : Type := Tensor [2, 2] F
def Read : Type := Tensor [2, 2, 1, 1] F
def a : Axis [2] := coord [2] 0
def b : Axis [2] := coord [2] 1
def at : Tile -> Axis [2] -> Axis [2] -> F := tensorAt [Tile]
def gather : Tile -> Read := fun (v : Tile) => tensor [Read] {at v b a, at v b a, at v b a, at v a b}
def scatter : Tile -> Read -> Tile := grad [Tile] gather
def seed : Read := tensor [Read] {fx [F] 7, fx [F] 3, fx [F] -7, fx [F] -3}
def proof order : (v : Tile) -> Path Tile (scatter v seed) (tensor [Tile] {fx [F] 0, fx [F] 0, fx [F] -3, fx [F] 0}) := fun (v : Tile) => refl
def grad : Type := quot (cell {grad, fxLookupD}) by Tags
def fxLookupD : grad := make grad fxLookupD
def test contextual : Path grad fxLookupD (make grad fxLookupD) := refl
