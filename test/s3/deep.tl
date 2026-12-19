def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def id : Bool -> Bool := fun (x : Bool) => x
def neg : Bool -> Bool := fold Bool Bool {no => t, yes => f}
def Stream : Type := quot (cocell {step : Bool}) by Depth 8
def alt : Bool -> Stream := unfold Stream Bool {step => id} {step => neg}
def first : Stream -> Bool := observe Stream {step}
def last : Stream -> Bool := observe Stream {step, step, step, step, step, step, step, step}
def Ends : Type := quot (cocell {initial : Bool, final : Bool}) by Depth 1
def ends : (x : Bool) -> Path Ends (pack Ends {initial => first (alt x), final => last (alt x)}) (pack Ends {initial => x, final => neg x}) := fun (x : Bool) => refl
def repeat : Bool -> Stream := unfold Stream Bool {step => id} {step => id}
def top : Path Bool (last (repeat t)) t := refl
