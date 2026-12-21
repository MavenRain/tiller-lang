use std::array::from_fn;
use std::ops::{Add, Mul, Sub};

#[derive(Clone, Copy, Debug, Eq, PartialEq, Ord, PartialOrd)]
struct Fx(i16);

const ONE: Fx = Fx(2048);

fn divide(x: i32, divisor: i32) -> Fx {
    let q = x.div_euclid(divisor);
    let r = x.rem_euclid(divisor);
    let up = 2 * r > divisor || (2 * r == divisor && q % 2 != 0);
    let bound = if x < 0 { i16::MIN } else { i16::MAX };
    Fx(i16::try_from(q + i32::from(up)).unwrap_or(bound))
}

impl Add for Fx {
    type Output = Self;
    fn add(self, rhs: Self) -> Self {
        Fx(self.0.saturating_add(rhs.0))
    }
}

impl Sub for Fx {
    type Output = Self;
    fn sub(self, rhs: Self) -> Self {
        Fx(self.0.saturating_sub(rhs.0))
    }
}

impl Mul for Fx {
    type Output = Self;
    fn mul(self, rhs: Self) -> Self {
        divide(i32::from(self.0) * i32::from(rhs.0), 2048)
    }
}

impl Fx {
    fn half(self) -> Self {
        divide(i32::from(self.0), 2)
    }

    fn exp_neg(self) -> Self {
        let bases = [
            38, 48, 62, 79, 102, 131, 168, 216, 277, 356, 457, 587, 753, 967, 1242, 1595, 2048,
        ];
        let x = self.0.clamp(-8192, 0) + 8192;
        let r = Fx(x % 512);
        let square = r * r;
        let last = divide(i32::from((square * r).0), 6);
        let index = usize::from(x.unsigned_abs() / 512);
        Fx(bases[index]) * (ONE + r + square.half() + last)
    }

    fn inv_root(self) -> Self {
        let small = [
            23170, 13377, 10362, 8758, 7723, 6986, 6426, 5983, 5620, 5316, 5056, 4831, 4634, 4459,
            4303, 4162, 4033, 3917, 3809, 3710, 3619, 3533, 3454, 3380, 3310, 3245, 3183, 3124,
            3069, 3017, 2967, 2919,
        ];
        let large = [
            4096, 2365, 1832, 1548, 1365, 1235, 1136, 1058, 993, 940, 894, 854, 819, 788, 761, 736,
            713, 692, 673, 656, 640, 625, 611, 597, 585, 574, 563, 552, 543, 533, 524, 516,
        ];
        let x = self.max(Fx(32));
        let i = usize::from(x.0.unsigned_abs());
        let seed = if i < 1024 {
            small[i / 32]
        } else {
            large[i / 1024]
        };
        (0..4).fold(Fx(seed), |y, _| y * (Fx(3072) - (x * y * y).half()))
    }
}

fn softmax(left: Fx, right: Fx) -> (Fx, Fx) {
    let high = left.max(right);
    let a = (left - high).exp_neg();
    let b = (right - high).exp_neg();
    let inv = (0..4).fold(ONE.half(), |s, _| s * (Fx(4096) - (a + b) * s));
    (a * inv, b * inv)
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
struct Vector<const N: usize>([Fx; N]);

type State = Vector<4>;

impl<const N: usize> Vector<N> {
    fn zip(self, other: Self, f: impl Fn(Fx, Fx) -> Fx) -> Self {
        Vector(from_fn(|i| f(self.0[i], other.0[i])))
    }

    fn scale(self, gain: Fx) -> Self {
        Vector(self.0.map(|x| x * gain))
    }

    fn dot(self, other: Self) -> Fx {
        fn sum(values: &[Fx]) -> Fx {
            match values {
                [] => Fx(0),
                [lane] => *lane,
                _ => {
                    let (left, right) = values.split_at(values.len() / 2);
                    sum(left) + sum(right)
                }
            }
        }
        sum(&self.zip(other, Fx::mul).0)
    }
}

impl State {
    fn norm(self, gain: Self) -> Self {
        let power = divide(i32::from(self.dot(self).0), 4) + Fx(1);
        self.scale(power.inv_root()).zip(gain, Fx::mul)
    }

    fn rotate(self) -> Self {
        let [a, b, c, d] = self.0;
        Vector([
            a * Fx(1107) - b * Fx(1723),
            a * Fx(1723) + b * Fx(1107),
            c - d * Fx(20),
            c * Fx(20) + d,
        ])
    }
}

#[derive(Clone, Copy)]
struct Matrix<const I: usize, const O: usize>([Vector<I>; O]);

impl<const I: usize, const O: usize> Matrix<I, O> {
    fn apply(&self, x: Vector<I>) -> Vector<O> {
        Vector(self.0.map(|row| row.dot(x)))
    }
}

#[derive(Clone, Copy)]
enum Piece {
    Red,
    Gold,
    Blue,
    Ink,
    Gray,
}

struct Llama {
    embedding: Matrix<4, 8>,
    attention: State,
    query: Matrix<4, 4>,
    key: Matrix<4, 4>,
    value: Matrix<4, 4>,
    mix: Matrix<4, 4>,
    feed: State,
    gate: Matrix<4, 8>,
    up: Matrix<4, 8>,
    down: Matrix<8, 4>,
    output: State,
    head: Matrix<4, 8>,
}

impl Llama {
    fn read(bytes: &[u8]) -> Result<Self, Error> {
        Gguf::parse(bytes).and_then(Self::weights)
    }

    fn weights(w: Gguf<'_>) -> Result<Self, Error> {
        Ok(Self {
            embedding: w.load("token_embd.weight")?,
            attention: w.gain("blk.0.attn_norm.weight")?,
            query: w.load("blk.0.attn_q.weight")?,
            key: w.load("blk.0.attn_k.weight")?,
            value: w.load("blk.0.attn_v.weight")?,
            mix: w.load("blk.0.attn_output.weight")?,
            feed: w.gain("blk.0.ffn_norm.weight")?,
            gate: w.load("blk.0.ffn_gate.weight")?,
            up: w.load("blk.0.ffn_up.weight")?,
            down: w.load("blk.0.ffn_down.weight")?,
            output: w.gain("output_norm.weight")?,
            head: w.load("output.weight")?,
        })
    }

    fn capture(&self, piece: Piece) -> State {
        let [_, begin, _, red, gold, blue, ink, gray] = self.embedding.0;
        let x = match piece {
            Piece::Red => red,
            Piece::Gold => gold,
            Piece::Blue => blue,
            Piece::Ink => ink,
            Piece::Gray => gray,
        };
        let past = begin.norm(self.attention);
        let now = x.norm(self.attention);
        let q = self.query.apply(now).rotate();
        let a = q.dot(self.key.apply(past)).half();
        let b = q.dot(self.key.apply(now).rotate()).half();
        let (p, s) = softmax(a, b);
        let context = self
            .value
            .apply(past)
            .scale(p)
            .zip(self.value.apply(now).scale(s), Fx::add);
        let h = x.zip(self.mix.apply(context), Fx::add);
        let z = h.norm(self.feed);
        let hidden = self
            .gate
            .apply(z)
            .zip(self.up.apply(z), |g, u| g * softmax(Fx(0), g).1 * u);
        h.zip(self.down.apply(hidden), Fx::add)
    }

    fn logits(&self, x: State) -> Vector<8> {
        self.head.apply(x.norm(self.output))
    }
}
