fn g1(model: &Llama) -> ([State; 4], State) {
    let states = [Piece::Red, Piece::Gold, Piece::Blue, Piece::Ink].map(|t| model.capture(t));
    let mean = |a: Fx, b: Fx| divide(i32::from(a.0) + i32::from(b.0), 2);
    let warm = states[0].zip(states[1], mean);
    let cool = states[2].zip(states[3], mean);
    let direction = warm.zip(cool, Fx::sub);
    assert_eq!(direction, Vector([3169, 1610, -1264, 1246].map(Fx)));
    (states, direction)
}
