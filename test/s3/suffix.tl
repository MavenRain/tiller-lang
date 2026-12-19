def Bool : Type := quot (cell {no, yes}) by Tags
def f : Bool := make Bool no
def t : Bool := make Bool yes
def Window : Type := quot (cell {empty, tok arity 1 : Bool}) by Last 2
def e : Window := make Window empty
def tok : Bool -> Window -> Window := make Window tok
def cat : Window -> Window -> Window := multiply Window
def left : Window -> Window := context Window 1 0
def right : Window -> Window := context Window 0 1
def ft : Window := tok t (tok f e)
def tf : Window := tok f (tok t e)
def Test : Type := quot (cell {pre, post, cut, append}) by Tags
def trace : Path (Test -> Window) (fold Test Window {pre => left (tok t e), post => right (tok t e), cut => tok f ft, append => cat ft tf}) (fold Test Window {pre => ft, post => tf, cut => tf, append => tf}) := refl
def Drop : Type := quot (cell {empty, tok arity 1 : Bool}) by Last 0
def none : Drop := make Drop empty
def drop : Bool -> Drop -> Drop := make Drop tok
def cap : Path Drop (drop t (drop f none)) none := refl
