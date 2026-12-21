fn g2(model: &Llama) -> (State, Fx, Fx, bool) {
    let (states, direction) = g1(model);
    let hidden = model.capture(Piece::Gray);
    let center = Vector(from_fn(|i| {
        divide(states.iter().map(|v| i32::from(v.0[i].0)).sum(), 4)
    }));
    let threshold = direction.dot(center);
    let score = direction.dot(hidden);
    let vote = score > threshold;
    assert_eq!((score, threshold, vote), (Fx(2076), Fx(661), true));
    (hidden, score, threshold, vote)
}
