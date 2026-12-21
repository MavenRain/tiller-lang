def fake : (A : Type) -> Path Type A A := fun (A : Type) => ua [fun (x : A) => x]
