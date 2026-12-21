include!("reader.rs");
include!("base.rs");
include!("control.rs");
include!("g1.rs");
include!("g2.rs");
include!("g3.rs");
include!("g4.rs");
include!("g5.rs");

const MODEL: &[u8] = include_bytes!("../../../build/llama.gguf");

fn trace(expected: &str, outputs: &[String]) {
    let actual = format!(
        "{{\"schema\":\"tiller-run-v1\",\"ok\":true,\"trace\":[{}],\"diagnostics\":[]}}\n",
        outputs.join(",")
    );
    assert_eq!(actual, expected);
}

fn tensor(name: &str, shape: &str, values: impl IntoIterator<Item = Fx>) -> String {
    let raw = values
        .into_iter()
        .map(|x| x.0.to_string())
        .collect::<Vec<_>>()
        .join(",");
    format!("{{\"name\":\"{name}\",\"bits\":16,\"scale\":11,\"shape\":[{shape}],\"raw\":[{raw}]}}")
}

fn class(name: &str, size: usize, rank: usize) -> String {
    format!("{{\"name\":\"{name}\",\"kind\":\"class\",\"size\":{size},\"rank\":{rank}}}")
}

#[test]
fn five_traces() -> Result<(), Error> {
    let model = Llama::read(MODEL)?;
    let (_, direction) = g1(&model);
    trace(
        include_str!("../../../examples/skill/g1.run.json"),
        &[tensor("direction", "4", direction.0)],
    );
    let (hidden, score, threshold, vote) = g2(&model);
    trace(
        include_str!("../../../examples/skill/g2.run.json"),
        &[
            tensor("hidden", "4", hidden.0),
            tensor("score", "", [score]),
            tensor("threshold", "", [threshold]),
            class("vote", 2, usize::from(vote)),
        ],
    );
    let (shifted, original, changed) = g3(&model);
    trace(
        include_str!("../../../examples/skill/g3.run.json"),
        &[
            tensor("shifted", "4", shifted.0),
            class("original", 8, original.0),
            class("changed", 8, changed.0),
        ],
    );
    let (residual, remaining) = g4(&model);
    trace(
        include_str!("../../../examples/skill/g4.run.json"),
        &[
            tensor("residual", "4", residual.0),
            tensor("remaining", "", [remaining]),
        ],
    );
    let (clean, leakage) = g5(&model);
    trace(
        include_str!("../../../examples/skill/g5.run.json"),
        &[
            tensor("clean", "4,4", clean.0.into_iter().flat_map(|v| v.0)),
            tensor("leakage", "4", leakage.0),
        ],
    );
    Ok(())
}

#[test]
fn truncated_fixture() {
    assert!(Llama::read(&MODEL[..MODEL.len() / 2]).is_err());
}

#[test]
fn balanced_sums() {
    let a = Vector([Fx(5), Fx(-9)]);
    assert_eq!(a.dot(Vector([ONE; 2])), Fx(-4));
    let b = Vector([ONE; 16]);
    assert_eq!(b.dot(b), Fx(i16::MAX));
    let x = Vector([Fx(30000), Fx(30000), Fx(-30000), Fx(-30000)]);
    assert_eq!(x.dot(Vector([ONE; 4])), Fx(-1));
}

#[test]
fn weights_round_and_saturate() -> Result<(), Error> {
    let read = |x: f32| Fx::from_f32(x.to_le_bytes());
    (i16::MIN..=i16::MAX).try_for_each(|raw| -> Result<(), Error> {
        let x = f32::from(raw);
        assert_eq!(read(x / 2048.0)?, Fx(raw));
        let even = if raw % 2 == 0 {
            raw
        } else {
            raw.saturating_add(1)
        };
        assert_eq!(read((x + 0.5) / 2048.0)?, Fx(even));
        Ok(())
    })?;
    assert_eq!(read(f32::MAX)?, Fx(i16::MAX));
    assert_eq!(read(f32::MIN)?, Fx(i16::MIN));
    assert_eq!(read(-0.0)?, Fx(0));
    assert_eq!(read(f32::from_bits(1))?, Fx(0));
    assert!(read(f32::INFINITY).is_err() && read(f32::NAN).is_err());
    Ok(())
}
