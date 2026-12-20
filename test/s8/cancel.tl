def F : Type := Fx [4, 1]
def V : Type := Tensor [1] F
def get : V -> F := fun (v : V) => (tensorAt [V]) v (coord [1] 0)
def self : F -> F := fun (x : F) => (fxSub [F]) x x
def bound : V -> V := fun (v : V) => tensor [V] {self (get v)}
def copied : V -> V := fun (v : V) => tensor [V] {(fxSub [F]) (get v) (get v)}
def low : V := tensor [V] {fx [F] -8}
def zero : V := tensor [V] {fx [F] 0}
def Results : Type := quot (cocell {bound : V, inline : V}) by Depth 1
def test cancellation : Path Results (pack Results {bound => (grad [V] bound) low low, inline => (grad [V] copied) low low}) (pack Results {bound => zero, inline => zero}) := refl
