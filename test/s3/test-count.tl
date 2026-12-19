def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Bad : Type := quot (cocell {x : Bool}) by Depth 0
