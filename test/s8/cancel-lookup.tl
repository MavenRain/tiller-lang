def F : Type := Fx [4, 1]
def V : Type := Tensor [1] F
def T : Type := quot (cocell {at : Axis [1] -> F}) by Depth 1
def get : V -> F := fun (v : V) => (tensorAt [V]) v (coord [1] 0)
def self : F -> F := fun (x : F) => (fxSub [F]) x x
def fixed : T := pack T {at => fun (i : Axis [1]) => fx [F] 4}
def varying : V -> T := fun (v : V) => pack T {at => fun (i : Axis [1]) => get v}
def plainBound : V -> V := fun (v : V) => tensor [V] {(fxLookup [T] 0 1) fixed (self (get v))}
def plainInline : V -> V := fun (v : V) => tensor [V] {(fxLookup [T] 0 1) fixed ((fxSub [F]) (get v) (get v))}
def slopeBound : V -> V := fun (v : V) => tensor [V] {(fxLookupD [T] 0 1) fixed (varying v) (self (get v))}
def slopeInline : V -> V := fun (v : V) => tensor [V] {(fxLookupD [T] 0 1) fixed (varying v) ((fxSub [F]) (get v) (get v))}
def valueBound : V -> V := fun (v : V) => tensor [V] {(fxLookupD [T] 0 1) (varying v) (varying v) (self (get v))}
def valueInline : V -> V := fun (v : V) => tensor [V] {(fxLookupD [T] 0 1) (varying v) (varying v) ((fxSub [F]) (get v) (get v))}
def low : V := tensor [V] {fx [F] -8}
def zero : V := tensor [V] {fx [F] 0}
def unit : V := tensor [V] {fx [F] 2}
def Results : Type := quot (cocell {plainB : V, plainI : V, slopeB : V, slopeI : V, valueB : V, valueI : V}) by Depth 1
def test cancelledLookup : Path Results (pack Results {plainB => (grad [V] plainBound) low unit, plainI => (grad [V] plainInline) low unit, slopeB => (grad [V] slopeBound) low unit, slopeI => (grad [V] slopeInline) low unit, valueB => (grad [V] valueBound) low unit, valueI => (grad [V] valueInline) low unit}) (pack Results {plainB => zero, plainI => zero, slopeB => zero, slopeI => zero, valueB => unit, valueI => unit}) := refl
