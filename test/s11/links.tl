-- Use test/s11/cycle.tl as a prelude. A reference can occur solely inside one chart.
def copied : Equiv [V, V] := cycle
def sourceEnd : I := i0
def local : V := point
def Sheet : I -> Type := fun (i : I) => Glue [V] {i = sourceEnd => copied}
def payload : (i : I) -> Sheet i := fun (i : I) => glue [V] {i = sourceEnd => copied : local} next
def read : (i : I) -> Sheet i -> V := fun (i : I) => fun (v : Sheet i) => unglue [V] {i = sourceEnd => copied} v
def observed : V := read i0 (payload i0)
def test chart : Path V observed next := refl
def proof original : Path V (payload i0) point := refl
