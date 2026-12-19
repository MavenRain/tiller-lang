def F : Type := Fx [16, 8]
def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def lt : F -> F -> Bool := fxLt [F, Bool]
def eq : F -> F -> Bool := fxEq [F, Bool]
def Facts : Type := quot (cocell {less : Bool, reverse : Bool, same : Bool, different : Bool, strict : Bool}) by Depth 1
def a : F := fx [F] -1
def b : F := fx [F] 0
def ordering : Path Facts (pack Facts {less => lt a b, reverse => lt b a, same => eq a a, different => eq a b, strict => lt a a}) (pack Facts {less => t, reverse => f, same => t, different => f, strict => f}) := refl
def Diagonal : Type := quot (cocell {less : Bool, equal : Bool}) by Depth 1
def diagonal : (x : F) -> Path Diagonal (pack Diagonal {less => lt x x, equal => eq x x}) (pack Diagonal {less => f, equal => t}) := fun (x : F) => refl
def select : Bool -> F := fold Bool F {no => a, yes => b}
def choose : Path F (select (lt a b)) b := refl
