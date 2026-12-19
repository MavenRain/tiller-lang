def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Bad : Type := quot (cell {e, tok arity 1 : Bool}) by Last 5
