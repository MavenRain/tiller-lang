def F : Type := Fx [8, 2]
def A : Type := Tensor [2, 3] F
def B : Type := Tensor [3, 2] F
def bad : A -> B := fun (x : A) => x
