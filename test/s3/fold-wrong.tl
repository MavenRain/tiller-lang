def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def bad : Bool -> Bool := fold Bool Bool {no => f, yes => Bool}
