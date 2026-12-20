-- Both intervention sites, all prompts and arbitrary directions.
def test unchangedPair : (site : Layer) -> (v : Vec) -> (p : Token) -> (q : Token) -> Path Logits (controlled site v zero p q) (forward p q) := fun (site : Layer) => fun (v : Vec) => fun (p : Token) => fun (q : Token) => refl
def test unchangedSingle : (site : Layer) -> (v : Vec) -> (q : Token) -> Path Logits (controlledOne site v zero q) (logits (initial q)) := fun (site : Layer) => fun (v : Vec) => fun (q : Token) => refl
