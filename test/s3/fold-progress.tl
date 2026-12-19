def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def ok : Path Bool f f := refl
def bad : Bool -> Bool := fold Bool Bool {yes => t}
def later : Path Bool t t := refl
