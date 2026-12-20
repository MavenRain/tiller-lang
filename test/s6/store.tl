def expectedHead : Logits := tensor [Logits] {fx [F] -432, fx [F] 1780, fx [F] 1158, fx [F] 1946, fx [F] 1453, fx [F] -1595, fx [F] -1859, fx [F] 164}
def inference : Logits := forward (coord [8] 1) (coord [8] 3)
def displayHead : Logits := inference
def test headMatches : Path Logits displayHead expectedHead := refl
def proof sameHead : Path (Tensor [4, 8] "F32") (weights "output.weight") headWeights := refl
def proof onOutput : (family : Logits -> I -> Type) -> (line : (i : I) -> family displayHead i) -> PathP (family displayHead) (line i0) (line i1) := fun (family : Logits -> I -> Type) => fun (line : (i : I) -> family displayHead i) => fun (i : I) => line i
