def F : Type := Fx [16, 8]
def I2 : Type := Axis [2]
def V : Type := Tensor [2] F
def get : V -> I2 -> F := tensorAt [V]
def repeat : F -> V := fun (x : F) => tensor [V] {x, x}
def atEither : (x : F) -> (i : I2) -> Path F (get (repeat x) i) x := fun (x : F) => fun (i : I2) => refl
def projection : (m : I2 -> I2) -> (x : F) -> (i : I2) -> Path F (get (repeat x) (m i)) x := fun (m : I2 -> I2) => fun (x : F) => fun (i : I2) => refl
def Pair : Type := quot (cocell {value : V, bias : F}) by Depth 1
def build : F -> Pair := fun (x : F) => pack Pair {value => repeat x, bias => x}
def retrieve : Pair -> V := observe Pair {value}
def exact : (x : F) -> Path V (retrieve (build x)) (repeat x) := fun (x : F) => refl
def OldNames : Type := quot (cell {weights, fx, Fx, Tensor, tensor, coord, dequant}) by Tags
def weights : OldNames := make OldNames weights
def Fx : OldNames := make OldNames Fx
def fx : OldNames := make OldNames fx
def names : Path OldNames weights weights := refl
