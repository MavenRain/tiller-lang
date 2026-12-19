def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Same : Type := quot (cell {l => 0, r => 0}) by Cyclic 2
def bad : Same -> Bool := fold Same Bool {l => f, r => t}
