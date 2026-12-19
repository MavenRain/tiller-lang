def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Other : Type := quot (cell {off, on}) by Tags
def bad : Other := t
