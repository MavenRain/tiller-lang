// Restricted GGUF v3 reader for the synthetic F32 fixture.
use std::collections::BTreeMap;
use std::fmt;

#[derive(Debug)]
enum Error {
    Short,
    Unsupported,
    BadTensor,
}

impl fmt::Display for Error {
    fn fmt(&self, out: &mut fmt::Formatter<'_>) -> fmt::Result {
        out.write_str(match self {
            Self::Short => "truncated fixture",
            Self::Unsupported => "unsupported GGUF fixture",
            Self::BadTensor => "missing or malformed tensor",
        })
    }
}

impl std::error::Error for Error {}

struct Reader<'a>(&'a [u8]);

impl<'a> Reader<'a> {
    fn take(&mut self, n: usize) -> Result<&'a [u8], Error> {
        let (prefix, rest) = self.0.split_at_checked(n).ok_or(Error::Short)?;
        self.0 = rest;
        Ok(prefix)
    }

    fn bytes<const N: usize>(&mut self) -> Result<[u8; N], Error> {
        self.take(N)?.try_into().map_err(|_| Error::Short)
    }

    fn word(&mut self) -> Result<u32, Error> {
        Ok(u32::from_le_bytes(self.bytes()?))
    }

    fn size(&mut self) -> Result<usize, Error> {
        usize::try_from(u64::from_le_bytes(self.bytes()?)).map_err(|_| Error::Unsupported)
    }

    fn string(&mut self) -> Result<&'a str, Error> {
        let n = self.size()?;
        std::str::from_utf8(self.take(n)?).map_err(|_| Error::Unsupported)
    }

    fn metadata(&mut self) -> Result<(), Error> {
        self.string()?;
        let tag = self.word()?;
        let (kind, count) = if tag == 9 {
            (self.word()?, self.size()?)
        } else {
            (tag, 1)
        };
        (0..count).try_for_each(|_| match kind {
            4..=6 => self.take(4).map(drop),
            7 => self.take(1).map(drop),
            8 => self.string().map(drop),
            _ => Err(Error::Unsupported),
        })
    }
}

impl Fx {
    // Decode a little-endian F32 directly. After the Q11 scale, a normal
    // significand has exponent e - 127 - 23 + 11, with e the biased field.
    fn from_f32(bytes: [u8; 4]) -> Result<Self, Error> {
        let bits = i32::from_le_bytes(bytes);
        let e = (bits >> 23) & 255;
        let m = (1 << 23) | (bits & 0x7f_ffff);
        match e {
            0..=114 => Ok(Fx(0)),
            115..=130 => Ok(divide(if bits < 0 { -m } else { m }, 1 << (139 - e))),
            131..=254 => Ok(Fx(if bits < 0 { i16::MIN } else { i16::MAX })),
            _ => Err(Error::BadTensor),
        }
    }
}

struct Tensor {
    axes: Vec<usize>,
    offset: usize,
}

struct Gguf<'a> {
    tensors: BTreeMap<&'a str, Tensor>,
    data: &'a [u8],
}

impl<'a> Gguf<'a> {
    fn parse(bytes: &'a [u8]) -> Result<Self, Error> {
        let mut r = Reader(bytes);
        (r.take(4)? == b"GGUF" && r.word()? == 3 && r.size()? == 12 && r.size()? == 21)
            .then_some(())
            .ok_or(Error::Unsupported)?;
        (0..21).try_for_each(|_| r.metadata())?;
        let mut tensors = BTreeMap::new();
        (0..12).try_for_each(|_| {
            let name = r.string()?;
            let rank = r.word()?;
            (1..=2)
                .contains(&rank)
                .then_some(())
                .ok_or(Error::BadTensor)?;
            let axes = (0..rank).map(|_| r.size()).collect::<Result<Vec<_>, _>>()?;
            (r.word()? == 0).then_some(()).ok_or(Error::Unsupported)?;
            let offset = r.size()?;
            tensors
                .insert(name, Tensor { axes, offset })
                .is_none()
                .then_some(())
                .ok_or(Error::BadTensor)
        })?;
        let start = (bytes.len() - r.0.len()).next_multiple_of(32);
        Ok(Self {
            tensors,
            data: bytes.get(start..).ok_or(Error::Short)?,
        })
    }

    fn load<const I: usize, const O: usize>(&self, name: &str) -> Result<Matrix<I, O>, Error> {
        let t = self.tensors.get(name).ok_or(Error::BadTensor)?;
        let axes = if O == 1 { vec![I] } else { vec![I, O] };
        (t.axes == axes && t.offset % 32 == 0)
            .then_some(())
            .ok_or(Error::BadTensor)?;
        let mut r = Reader(self.data.get(t.offset..).ok_or(Error::Short)?);
        let mut rows = [Vector([Fx(0); I]); O];
        rows.iter_mut()
            .flat_map(|row| &mut row.0)
            .try_for_each(|x| {
                *x = Fx::from_f32(r.bytes()?)?;
                Ok(())
            })?;
        Ok(Matrix(rows))
    }

    fn gain(&self, name: &str) -> Result<State, Error> {
        Ok(self.load::<4, 1>(name)?.0[0])
    }
}
