def A : Type := Axis [2]
def id : A -> A := fun (x : A) => x
def constant : A -> A := fun (x : A) => coord [2] 0
def fake : Equiv [A, A] := equiv [A, A] id constant (fun (x : A) => refl) (fun (y : A) => refl) (fun (z : A) => refl)
