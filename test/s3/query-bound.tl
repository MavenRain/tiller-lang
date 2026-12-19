def Unit : Type := quot (cell {only}) by Tags
def Index : Type := quot (cell {z => 0, s arity 1 => 1}) by Cyclic 32
def TooMany : Type := quot (cocell {lookup : Index -> Unit, extra : Unit}) by Depth 1
