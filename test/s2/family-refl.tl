def bad : (A : Type) -> (p : Path Type A A) -> (x : A) -> PathP p x x := fun (A : Type) => fun (p : Path Type A A) => fun (x : A) => -- same ends only
refl
