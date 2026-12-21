def A : Type := Axis [1]
def B : Type := quot (cell {one : A, extra}) by Tags
def up : A -> B := make B one
def down : B -> A := fold B A {one => fun (x : A) => x, extra => coord [1] 0}
def fake : Equiv [A, B] := equiv [A, B] up down (fun (x : A) => refl) (fun (y : B) => refl) (fun (z : A) => refl)
