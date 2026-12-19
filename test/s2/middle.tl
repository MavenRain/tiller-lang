def bad : (A : Type) -> (x : A) -> (p : Path A x x) -> Path (Path A x x) p refl := -- arbitrary loop
fun (A : Type) => fun (x : A) => fun (p : Path A x x) => -- cannot identify with refl
refl
