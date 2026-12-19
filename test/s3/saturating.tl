def Count : Type := quot (cell {empty => 0, tick arity 1 => 1} where {tick tick tick = tick tick}) by Sat 2
def e : Count := make Count empty
def tick : Count -> Count := make Count tick
def full : Count := tick (tick e)
def add : Count -> Count -> Count := multiply Count
def None : Type := quot (cell {none => 0, tick arity 1 => 0}) by Sat 0
def none : None := make None none
def up : None -> None := make None tick
def Caps : Type := quot (cocell {low : Count, high : Count, sum : Count, zero : None}) by Depth 1
def limits : Path Caps (pack Caps {low => add e (tick e), high => tick full, sum => add full full, zero => up none}) (pack Caps {low => tick e, high => full, sum => full, zero => none}) := refl
