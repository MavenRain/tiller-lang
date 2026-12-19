def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def bad : Bool -> Type := fold Bool Type {no => Bool, yes => Bool}
