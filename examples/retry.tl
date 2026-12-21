def Prior : Type := quot (cell {unused, identical, conflicting}) by Tags
def Action : Type := quot (cell {execute, replay, refuse}) by Tags
def DebitCount : Type := quot (cell {none => 0, debit arity 1 => 1}) by Sat 2
def Audit : Type := quot (cocell {initial : Action, duplicate : Action, changed : Action, payments : DebitCount}) by Depth 1
def decide : Prior -> Action := fold Prior Action {unused => make Action execute, identical => make Action replay, conflicting => make Action refuse}
def charge : Action -> DebitCount := fold Action DebitCount {execute => (make DebitCount debit) (make DebitCount none), replay => make DebitCount none, refuse => make DebitCount none}
def initial : Action := decide (make Prior unused)
def duplicate : Action := decide (make Prior identical)
def changed : Action := decide (make Prior conflicting)
def total : DebitCount := (multiply DebitCount) (charge initial) ((multiply DebitCount) (charge duplicate) (charge changed))
def test once : Path Audit (pack Audit {initial => initial, duplicate => duplicate, changed => changed, payments => total}) (pack Audit {initial => make Action execute, duplicate => make Action replay, changed => make Action refuse, payments => (make DebitCount debit) (make DebitCount none)}) := refl
