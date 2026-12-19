-- Conversion of these independent but equal products is intentionally substantial.
def dup : Type1 -> Type1 := fun (X : Type1) => X -> X
def L : Type1 := dup (dup (dup (dup (dup (dup (dup (dup (dup (dup Type)))))))))
def R : Type1 := dup (dup (dup (dup (dup (dup (dup (dup (dup (dup Type)))))))))
def grouped : Path (L -> R) (fun (x : L) => ((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((x))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))) (fun (x : L) => x) := refl
