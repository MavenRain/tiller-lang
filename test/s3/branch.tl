def Tree : Type := quot (cell {leaf => 1, fork arity 2 => 0} where {leaf leaf = fork}) by Cyclic 2
def tip : Tree := make Tree leaf
def fork : Tree -> Tree -> Tree := make Tree fork
def count : Tree -> Tree := fold Tree Tree {leaf => tip, fork => fork}
def even : Tree := fork tip tip
def reduce : Path Tree (count (fork tip (fork even tip))) even := refl
def open : (x : Tree) -> (y : Tree) -> Path Tree (count (fork x y)) (fork (count x) (count y)) := fun (x : Tree) => fun (y : Tree) => refl
