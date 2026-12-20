def F : Type := Fx [8, 3]
def X : Type := Tensor [2] F
def Y : Type := Tensor [1, 2] F
def f : X -> Y := fun (x : X) => tensor [Y] {(tensorAt [X]) x (coord [2] 0), (tensorAt [X]) x (coord [2] 1)}
def v : X := tensor [X] {fx [F] 2, fx [F] 3}
def bad : X := (grad [X] f) v v
