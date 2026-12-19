def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Bad : Type := quot (cocell {get : Bool -> Type}) by Depth 1
