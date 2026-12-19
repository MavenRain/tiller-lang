def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Tie : Type := quot (cocell {x : Bool, y : Bool} where {x = y}) by Depth 1
def bad : Tie := pack Tie {x => f, y => t}
