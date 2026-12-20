def F : Type := Fx [8, 2]
def f : F -> F := fun (x : F) => x
def bad : F := grad [F] f
