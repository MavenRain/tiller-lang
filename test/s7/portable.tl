-- Rename and reorder the S5 model graph and change an unused binding.
def Sample : Type := Fx [16, 8]
def Wire : Type := Tensor [2, 4] "F32"
def Unused : Type := Axis [17]
def V : Type := Tensor [2, 4] Sample
def readLane : V -> Sample := fun (x : V) => (tensorAt [V]) x (coord [2] 1) (coord [4] 0)
def source : Wire := weights "blk.0.f32"
def values : V := dequant [Sample] source
def reference : V := values
def renamed : Sample := readLane reference
def test pinned : Path Sample renamed (fx [Sample] 384) := refl
