def Count : Type := quot (cell {empty => 0, tick arity 1 => 1} where {tick tick tick = tick tick}) by Sat 2
def e : Count := make Count empty
def tick : Count -> Count := make Count tick
def full : Count := tick (tick e)
def add : Count -> Count -> Count := multiply Count
def capped : (x : Count) -> Path Count (add x full) full := fun (x : Count) => refl
