monoid Four := {0 1 2 3, 1 2 3 0, 2 3 0 1, 3 0 1 2}
def Even : Type := quot (cell {start => 0, hop arity 1 => 2} where {hop hop = start}) by Four
def e : Even := make Even start
def h : Even -> Even := make Even hop
def add : Even -> Even -> Even := multiply Even
def shift : Even -> Even := context Even 1 1
def copy : Even -> Even := fold Even Even {start => e, hop => h}
def Result : Type := quot (cocell {sum : Even, action : Even, repeat : Even, folded : Even}) by Depth 1
def orbit : Path Result (pack Result {sum => add (h e) (h e), action => shift e, repeat => h (h e), folded => copy (h (h (h e)))}) (pack Result {sum => e, action => h e, repeat => e, folded => h e}) := refl
