def V : Type := Tensor [1] (Fx [8, 2])
def bad : (V -> V) -> V -> V -> V := fun (f : V -> V) => grad [V] f
