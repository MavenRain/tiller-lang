def Z4 : Type := quot (cell {base => 0, inc arity 1 => 1, dec arity 1 => 3} where {inc dec = base, inc inc inc inc = base}) by Cyclic 4
def z : Z4 := make Z4 base
def inc : Z4 -> Z4 := make Z4 inc
def dec : Z4 -> Z4 := make Z4 dec
def plus : Z4 -> Z4 -> Z4 := multiply Z4
def Wrap : Type := quot (cocell {up : Z4, down : Z4, sum : Z4}) by Depth 1
def wrap : Path Wrap (pack Wrap {up => inc (dec z), down => dec z, sum => plus (dec z) (dec z)}) (pack Wrap {up => z, down => inc (inc (inc z)), sum => inc (inc z)}) := refl
def shift : Z4 -> Z4 := context Z4 1 2
def same : Path Z4 (shift (inc z)) z := refl
