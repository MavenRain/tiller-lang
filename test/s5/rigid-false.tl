def F : Type := Fx [16, 8]
def bad : (x : F) -> Path F ((fxAdd [F]) x (fx [F] 1)) x := fun (x : F) => refl
