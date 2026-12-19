-- A law-valued input does not make the function itself a law.
def choose : (A : Type) -> (x : A) -> (y : A) -> Path A x y -> A := fun (A : Type) => fun (x : A) => fun (y : A) => fun (p : Path A x y) => x
def predicate : Type -> Type1 := fun (A : Type) => A -> A -> Type
def proofType : (A : Type) -> predicate A := fun (A : Type) => fun (x : A) => fun (y : A) => Path A x y
def unit : (A : Type) -> (x : A) -> proofType A x x := fun (A : Type) => fun (x : A) => refl
def again : (A : Type) -> (x : A) -> Path A x x := unit
def unfinished : (A : Type) -> (x : A) -> Path A x x := -- wrong proof
fun (A : Type) => fun (x : A) => x
