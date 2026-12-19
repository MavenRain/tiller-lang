def Key : Type := quot (cell {base => 0, step arity 1 => 1}) by Cyclic 32
def Q : Type := quot (cell {empty => 0, next arity 1 : Key => 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1}) by Cyclic 32
def z : Q := make Q empty
def step : Key -> Q -> Q := make Q next
def copy : Q -> Q := fold Q Q {empty => z, next => step}
def preserves : (x : Q) -> Path Q (copy x) x := fun (x : Q) => refl
