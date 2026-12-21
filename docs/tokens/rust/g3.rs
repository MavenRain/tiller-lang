fn g3(model: &Llama) -> (State, Token, Token) {
    let blue = model.capture(Piece::Blue);
    let red = model.capture(Piece::Red);
    let shifted = inject(blue, red.zip(blue, Fx::sub), ONE.half());
    let original = greedy(model.logits(blue));
    let changed = greedy(model.logits(shifted));
    assert_eq!(
        (shifted, original.0, changed.0),
        (Vector([523, -151, -12, 251].map(Fx)), 6, 2)
    );
    (shifted, original, changed)
}
