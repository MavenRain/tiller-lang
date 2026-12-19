def F : Type := Fx [8, 2]
def bad : (x : F) -> Path F ((fxDiv [F] 2) x) ((fxDiv [F] 3) x) := fun (x : F) => refl
