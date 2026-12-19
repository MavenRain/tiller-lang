def bad : (A : Type) -> (u : I -> A) -> (i : I) -> Path A (hcomp A {i = i0 => u, i = i1 => u} (u i0)) (u i1) := fun (A : Type) => fun (u : I -> A) => fun (i : I) => -- not a covering face
refl
