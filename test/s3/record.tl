def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Fin3 : Type := quot (cell {zero => 0, succ arity 1 => 1}) by Cyclic 3
def z : Fin3 := make Fin3 zero
def s : Fin3 -> Fin3 := make Fin3 succ
def top : Fin3 := s (s z)
def Frame : Type := quot (cocell {present : Bool, index : Fin3}) by Depth 1
def frame : Bool -> Fin3 -> Frame := fun (x : Bool) => fun (i : Fin3) => pack Frame {present => x, index => i}
def present : Frame -> Bool := observe Frame {present}
def index : Frame -> Fin3 := observe Frame {index}
def round : (x : Bool) -> (i : Fin3) -> Path Frame (frame (present (frame x i)) (index (frame x i))) (frame x i) := fun (x : Bool) => fun (i : Fin3) => refl
def select : (x : Bool) -> Path Fin3 (index (frame x top)) top := fun (x : Bool) => refl
def F : Frame -> Type := fun (s : Frame) => Path Fin3 (index s) (index s)
def dep : (p : Path Frame (frame f z) (frame t top)) -> PathP (fun (i : I) => F (p i)) refl refl := fun (p : Path Frame (frame f z) (frame t top)) => fun (i : I) => refl
