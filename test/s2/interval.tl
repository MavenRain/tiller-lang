-- The middle is generic. No Boolean complement is used.
def bounds : Path (I -> I) (fun (i : I) => meet (join i i0) i1) (fun (i : I) => i) := refl
def absorb : (i : I) -> (j : I) -> Path I (join (meet i j) i) i := fun (i : I) => fun (j : I) => refl
def distribute : (i : I) -> (j : I) -> (k : I) -> Path I (meet i (join j k)) (join (meet j i) (meet i k)) := fun (i : I) => fun (j : I) => fun (k : I) => refl
def dual : (i : I) -> (j : I) -> (k : I) -> Path I (join i (meet j k)) (meet (join k i) (join i j)) := fun (i : I) => fun (j : I) => fun (k : I) => refl
def segment : Path I i0 i1 := fun (i : I) => i
def segmentBeta : Path (I -> I) (fun (j : I) => segment j) (fun (j : I) => j) := refl
def square : (i : I) -> Path I i0 i := fun (i : I) => fun (j : I) => meet i j
def partial : Path (I -> I -> I) join (fun (i : I) => fun (j : I) => join j i) := refl
