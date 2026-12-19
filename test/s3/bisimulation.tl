def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def id : Bool -> Bool := fun (x : Bool) => x
def neg : Bool -> Bool := fold Bool Bool {no => t, yes => f}
def Once : Type := quot (cocell {bit : Bool}) by Depth 1
def stable : Bool -> Once := unfold Once Bool {bit => id} {bit => id}
def alternating : Bool -> Once := unfold Once Bool {bit => id} {bit => neg}
def cut : (x : Bool) -> Path Once (stable x) (alternating x) := fun (x : Bool) => refl
def Choice : Type := quot (cocell {at : Bool -> Bool}) by Depth 2
def answer : Bool -> Bool -> Bool := fun (s : Bool) => fun (i : Bool) => s
def step : Bool -> Bool -> Bool := fun (s : Bool) => fun (i : Bool) => i
def machine : Bool -> Choice := unfold Choice Bool {at => answer} {at => step}
def ask : Choice -> Bool -> Bool -> Bool := observe Choice {at, at}
def select : (s : Bool) -> (i : Bool) -> (j : Bool) -> Path Bool (ask (machine s) i j) i := fun (s : Bool) => fun (i : Bool) => fun (j : Bool) => refl
