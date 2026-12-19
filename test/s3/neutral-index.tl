def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def id : Bool -> Bool := fun (x : Bool) => x
def neg : Bool -> Bool := fold Bool Bool {no => t, yes => f}
def Test : Type := quot (cocell {get : Bool -> Bool}) by Depth 2
def answer : Bool -> Bool -> Bool := fun (x : Bool) => fun (i : Bool) => i
def transition : Bool -> Bool -> Bool := fun (x : Bool) => fun (i : Bool) => neg x
def view : Bool -> Test := unfold Test Bool {get => answer} {get => transition}
def read : Test -> Bool -> Bool -> Bool := observe Test {get, get}
def bad : (x : Bool) -> (y : Bool) -> Path Bool (read (view f) t x) (read (view f) t y) := fun (x : Bool) => fun (y : Bool) => refl
