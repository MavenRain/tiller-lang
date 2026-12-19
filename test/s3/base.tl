def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def id : Bool -> Bool := fun (x : Bool) => x
def beta : (x : Bool) -> Path Bool (id x) x := fun (x : Bool) => refl
