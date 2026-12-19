def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def bad : Bool -> Bool -> Bool := fun (x : Bool) => fold Bool Bool {no => x, yes => x}
