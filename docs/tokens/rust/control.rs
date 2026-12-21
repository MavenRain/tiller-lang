#[derive(Debug, Eq, PartialEq)]
struct Token(usize);

fn greedy(scores: Vector<8>) -> Token {
    let best = (1..8).fold(0, |i, j| if scores.0[j] > scores.0[i] { j } else { i });
    Token(best)
}

fn inject(h: State, direction: State, gain: Fx) -> State {
    h.zip(direction.scale(gain), Fx::add)
}

fn ablate(h: State, unit: State) -> State {
    h.zip(unit.scale(h.dot(unit)), Fx::sub)
}

type Square = Matrix<4, 4>;

fn transpose(w: Square) -> Square {
    Matrix(from_fn(|i| Vector(from_fn(|j| w.0[j].0[i]))))
}

fn orthogonalise(w: Square, unit: State) -> Square {
    transpose(Matrix(transpose(w).0.map(|col| ablate(col, unit))))
}
