def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Lost : Type := quot (cell {forget : Bool => 1 1}) by Cyclic 2
def bad : Lost -> Bool := fold Lost Bool {forget => fun (x : Bool) => x}
