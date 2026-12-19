def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
monoid Four := {0 1 2 3, 1 2 3 0, 2 3 0 1, 3 0 1 2}
def Even : Type := quot (cell {start => 0, hop arity 1 => 2} where {hop hop = start}) by Four
def e : Even := make Even start
def h : Even -> Even := make Even hop
def bad : Even -> Bool := fold Even Bool {start => f, hop => fun (x : Bool) => t}
