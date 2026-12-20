def V : Type := Tensor [1] (Fx [8, 2])
def G : Type := Fx [8, 3]
def Y : Type := Tensor [1] G
def f : V -> Y := fun (v : V) => tensor [Y] {fx [G] 0}
def bad : V -> V -> V := grad [V] f
