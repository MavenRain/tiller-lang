monoid Switch := {0 1, 1 0}
def Flag : Type := quot (cell {off => 0, on => 1}) by Switch
def dark : Flag := make Flag off
def light : Flag := make Flag on
def forward : Flag -> Flag := fun (x : Flag) => x
def choice : Flag := forward dark
def read : Flag := choice
def display : Flag := forward read
def Snapshot : Type := quot (cocell {direct : Flag, via : Flag}) by Depth 1
def test visible : Path Snapshot (pack Snapshot {direct => read, via => display}) (pack Snapshot {direct => choice, via => choice}) := refl
def contract neutral : (x : Flag) -> Path Flag ((multiply Flag) choice x) x := fun (x : Flag) => refl
def proof lift : (F : Flag -> I -> Type) -> (line : (i : I) -> F display i) -> PathP (F display) (line i0) (line i1) := fun (F : Flag -> I -> Type) => fun (line : (i : I) -> F display i) => fun (i : I) => line i
def Agreement : Type := Path Flag display choice
def stable : Agreement := refl
def unrelated : Path Flag light light := refl
def Alias : Type := Flag
def side : Flag := light
def relay : Flag := side
