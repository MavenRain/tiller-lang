fn g4(model: &Llama) -> (State, Fx) {
    let unit = Vector([1, -1, 1, 1].map(|x| Fx(x * ONE.half().0)));
    let residual = ablate(model.capture(Piece::Red), unit);
    let remaining = residual.dot(unit);
    assert_eq!(
        (unit.dot(unit), residual, remaining),
        (ONE, Vector([1770, 980, -1139, 352].map(Fx)), Fx(1))
    );
    (residual, remaining)
}
