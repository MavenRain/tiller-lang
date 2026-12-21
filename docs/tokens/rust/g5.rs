fn g5(model: &Llama) -> (Square, State) {
    let unit = Vector([1, -1, 1, 1].map(|x| Fx(x * ONE.half().0)));
    let clean = orthogonalise(model.mix, unit);
    let leakage = transpose(clean).apply(unit);
    assert_eq!((unit.dot(unit), leakage), (ONE, Vector([Fx(0); 4])));
    (clean, leakage)
}
