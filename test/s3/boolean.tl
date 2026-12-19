def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Pair : Type := quot (cocell {fst : Bool, snd : Bool}) by Depth 1
def pair : Bool -> Bool -> Pair := fun (x : Bool) => fun (y : Bool) => pack Pair {fst => x, snd => y}
def fst : Pair -> Bool := observe Pair {fst}
def snd : Pair -> Bool := observe Pair {snd}
def neg : Bool -> Bool := fold Bool Bool {no => t, yes => f}
def both : Path Pair (pair (neg f) (neg t)) (pair t f) := refl
def project : (x : Bool) -> (y : Bool) -> Path Pair (pair (fst (pair x y)) (snd (pair x y))) (pair x y) := fun (x : Bool) => fun (y : Bool) => refl
def eta : (x : Bool) -> Path Bool ((fun (b : Bool) => fst (pair b f)) x) x := fun (x : Bool) => refl
def fiber : (P : Bool -> Type) -> (x : Bool) -> (u : P x) -> Path (P (fst (pair x t))) u u := fun (P : Bool -> Type) => fun (x : Bool) => fun (u : P x) => refl
def line : (p : Path Pair (pair f t) (pair t f)) -> PathP (fun (i : I) => Path Bool (fst (p i)) (fst (p i))) refl refl := fun (p : Path Pair (pair f t) (pair t f)) => fun (i : I) => refl
