-- A three-cycle distinguishes the forward action from its inverse.
def F : Type := Fx [8, 1]
def V : Type := Tensor [3] F
def at : V -> Axis [3] -> F := tensorAt [V]
def rotate : V -> V := fun (x : V) => tensor [V] {at x (coord [3] 1), at x (coord [3] 2), at x (coord [3] 0)}
def undo : V -> V := fun (x : V) => tensor [V] {at x (coord [3] 2), at x (coord [3] 0), at x (coord [3] 1)}
def cycle : Equiv [V, V] := equiv [V, V] rotate undo (fun (x : V) => refl) (fun (y : V) => refl) (fun (x : V) => refl)
def span : TwPath [Type] V V := twist [V] (ua [cycle]) refl
def point : V := tensor [V] {fx [F] -8, fx [F] 5, fx [F] 12}
def next : V := transport span point
def previous : V := transport (swap [span]) point
def peak : V := transport (fun (i : I) => span (left [i])) point
def Observed : Type := quot (cocell {next : V, previous : V, peak : V, roundTrip : V}) by Depth 1
def test directions : Path Observed (pack Observed {next => next, previous => previous, peak => peak, roundTrip => transport (swap [span]) next}) (pack Observed {next => tensor [V] {fx [F] 5, fx [F] 12, fx [F] -8}, previous => tensor [V] {fx [F] 12, fx [F] -8, fx [F] 5}, peak => next, roundTrip => point}) := refl
