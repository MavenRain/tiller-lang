def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Bad : Type := quot (cell {read : Bool => 1 1} where {read 2 = read 0}) by Cyclic 2
