//! Port of `Sf2Reader.cpp`: a SoundFont decoded to flat record tables.
//!
//! Every read goes through `get()`, so no input can index out of range.

pub const PRESET_HEADER_BYTES: usize = 38;
pub const BAG_BYTES: usize = 4;
pub const MODULATOR_BYTES: usize = 10;
pub const GENERATOR_BYTES: usize = 4;
pub const INSTRUMENT_BYTES: usize = 22;
pub const SAMPLE_HEADER_BYTES: usize = 46;
pub const NAME_BYTES: usize = 20;

/// Same values as `Sf2Error` in `Sf2Error.h`; `Ok` is 0 there and has no variant here.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(i32)]
pub enum Sf2Error {
    TooSmall = 1,
    NotRiff,
    NotSfbk,
    TruncatedChunk,
    MissingInfoList,
    MissingSdtaList,
    MissingPdtaList,
    MissingChunk,
    BadVersion,
    BadRecordSize,
    EmptyRecordTable,
    InconsistentSampleData,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct PresetHeader {
    pub name: Vec<u8>,
    pub preset: u16,
    pub bank: u16,
    pub bag_index: u16,
    pub library: u32,
    pub genre: u32,
    pub morphology: u32,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Instrument {
    pub name: Vec<u8>,
    pub bag_index: u16,
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Bag {
    pub generator_index: u16,
    pub modulator_index: u16,
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Generator {
    pub oper: u16,
    pub amount_u16: u16,
    pub amount_s16: i16,
    pub amount_lo: u8,
    pub amount_hi: u8,
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Modulator {
    pub source_oper: u16,
    pub destination_oper: u16,
    pub amount: i16,
    pub amount_source_oper: u16,
    pub transform_oper: u16,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct SampleHeader {
    pub name: Vec<u8>,
    pub start: u32,
    pub end: u32,
    pub start_loop: u32,
    pub end_loop: u32,
    pub sample_rate: u32,
    pub original_pitch: u8,
    pub pitch_correction: i8,
    pub sample_link: u16,
    pub sample_type: u16,
}

impl SampleHeader {
    pub fn is_rom(&self) -> bool {
        self.sample_type & 0x8000 != 0
    }
}

/// Sample data stays a view into the caller's buffer, as in the C++.
#[derive(Clone, Debug, Default)]
pub struct RawBank<'a> {
    pub version_major: u16,
    pub version_minor: u16,
    pub sound_engine: Vec<u8>,
    pub name: Vec<u8>,
    pub rom_name: Vec<u8>,

    pub presets: Vec<PresetHeader>,
    pub preset_bags: Vec<Bag>,
    pub preset_modulators: Vec<Modulator>,
    pub preset_generators: Vec<Generator>,

    pub instruments: Vec<Instrument>,
    pub instrument_bags: Vec<Bag>,
    pub instrument_modulators: Vec<Modulator>,
    pub instrument_generators: Vec<Generator>,

    pub sample_headers: Vec<SampleHeader>,

    pub sample_data: &'a [u8],
    pub sample_data24: &'a [u8],
}

fn u8_at(p: &[u8], i: usize) -> u8 {
    p.get(i).copied().unwrap_or(0)
}

fn u16_at(p: &[u8], i: usize) -> u16 {
    u16::from(u8_at(p, i)) | (u16::from(u8_at(p, i + 1)) << 8)
}

fn u32_at(p: &[u8], i: usize) -> u32 {
    u32::from(u16_at(p, i)) | (u32::from(u16_at(p, i + 2)) << 16)
}

/// Fixed-width name: up to 20 bytes, cut at NUL, trailing spaces dropped.
fn name_at(p: &[u8]) -> Vec<u8> {
    let field = p.get(..NAME_BYTES).unwrap_or(p);
    let mut out: Vec<u8> = field.iter().copied().take_while(|&c| c != 0).collect();
    while out.last() == Some(&b' ') {
        out.pop();
    }
    out
}

fn zero_terminated(chunk: &[u8]) -> Vec<u8> {
    chunk.iter().copied().take_while(|&c| c != 0).collect()
}

struct Chunk<'a> {
    id: [u8; 4],
    payload: &'a [u8],
}

enum Walk<'a> {
    Got(Chunk<'a>),
    End,
    Truncated,
}

/// Next RIFF chunk; the pad byte after an odd payload is skipped but not required.
fn next_chunk<'a>(region: &'a [u8], offset: &mut usize) -> Walk<'a> {
    let Some(rest) = region.get(*offset..) else {
        return Walk::End;
    };
    if rest.len() < 8 {
        return Walk::End;
    }
    let id = [rest[0], rest[1], rest[2], rest[3]];
    let declared = u32_at(rest, 4) as usize;
    let Some(payload) = rest.get(8..).and_then(|p| p.get(..declared)) else {
        return Walk::Truncated;
    };
    let advance = 8 + declared + (declared & 1);
    *offset = if advance > rest.len() {
        region.len()
    } else {
        *offset + advance
    };
    Walk::Got(Chunk { id, payload })
}

fn record_count(chunk: &[u8], record_bytes: usize) -> Result<usize, Sf2Error> {
    if !chunk.len().is_multiple_of(record_bytes) {
        return Err(Sf2Error::BadRecordSize);
    }
    match chunk.len() / record_bytes {
        0 => Err(Sf2Error::EmptyRecordTable),
        total => Ok(total - 1), // strip EOP / EOI / EOS
    }
}

fn records(chunk: &[u8], record_bytes: usize, count: usize) -> impl Iterator<Item = &[u8]> {
    chunk.chunks_exact(record_bytes).take(count)
}

fn bag(p: &[u8]) -> Bag {
    Bag {
        generator_index: u16_at(p, 0),
        modulator_index: u16_at(p, 2),
    }
}

fn modulator(p: &[u8]) -> Modulator {
    Modulator {
        source_oper: u16_at(p, 0),
        destination_oper: u16_at(p, 2),
        amount: u16_at(p, 4) as i16,
        amount_source_oper: u16_at(p, 6),
        transform_oper: u16_at(p, 8),
    }
}

fn generator(p: &[u8]) -> Generator {
    Generator {
        oper: u16_at(p, 0),
        amount_u16: u16_at(p, 2),
        amount_s16: u16_at(p, 2) as i16,
        amount_lo: u8_at(p, 2),
        amount_hi: u8_at(p, 3),
    }
}

/// Port of `x10::sf2::read`. The C++ leaves a partly filled bank on error; this returns none.
pub fn read(data: &[u8]) -> Result<RawBank<'_>, Sf2Error> {
    if data.len() < 12 {
        return Err(Sf2Error::TooSmall);
    }
    if &data[0..4] != b"RIFF" {
        return Err(Sf2Error::NotRiff);
    }
    if &data[8..12] != b"sfbk" {
        return Err(Sf2Error::NotSfbk);
    }
    let body = &data[12..];

    let (mut info, mut sdta, mut pdta): (&[u8], &[u8], &[u8]) = (&[], &[], &[]);
    let mut offset = 0;
    loop {
        match next_chunk(body, &mut offset) {
            Walk::Truncated => return Err(Sf2Error::TruncatedChunk),
            Walk::End => break,
            Walk::Got(c) => {
                if &c.id != b"LIST" || c.payload.len() < 4 {
                    continue;
                }
                let (kind, content) = c.payload.split_at(4);
                match kind {
                    b"INFO" => info = content,
                    b"sdta" => sdta = content,
                    b"pdta" => pdta = content,
                    _ => {}
                }
            }
        }
    }
    if info.is_empty() {
        return Err(Sf2Error::MissingInfoList);
    }
    if pdta.is_empty() {
        return Err(Sf2Error::MissingPdtaList);
    }

    let mut out = RawBank::default();

    let mut have_version = false;
    offset = 0;
    loop {
        match next_chunk(info, &mut offset) {
            Walk::Truncated => return Err(Sf2Error::TruncatedChunk),
            Walk::End => break,
            Walk::Got(c) => match &c.id {
                b"ifil" if c.payload.len() >= 4 => {
                    out.version_major = u16_at(c.payload, 0);
                    out.version_minor = u16_at(c.payload, 2);
                    have_version = true;
                }
                b"isng" => out.sound_engine = zero_terminated(c.payload),
                b"INAM" => out.name = zero_terminated(c.payload),
                b"irom" => out.rom_name = zero_terminated(c.payload),
                _ => {}
            },
        }
    }
    if !have_version {
        return Err(Sf2Error::MissingChunk);
    }
    if out.version_major != 2 {
        return Err(Sf2Error::BadVersion);
    }

    let (mut smpl, mut sm24): (&[u8], &[u8]) = (&[], &[]);
    offset = 0;
    loop {
        match next_chunk(sdta, &mut offset) {
            Walk::Truncated => return Err(Sf2Error::TruncatedChunk),
            Walk::End => break,
            Walk::Got(c) => match &c.id {
                b"smpl" => smpl = c.payload,
                b"sm24" => sm24 = c.payload,
                _ => {}
            },
        }
    }
    if smpl.len() % 2 != 0 {
        return Err(Sf2Error::InconsistentSampleData);
    }
    out.sample_data = smpl;
    // A mismatched sm24 is ignored, not an error (spec).
    if !sm24.is_empty() && sm24.len() == smpl.len() / 2 {
        out.sample_data24 = sm24;
    }

    // Index order: phdr pbag pmod pgen inst ibag imod igen shdr.
    const IDS: [&[u8; 4]; 9] = [
        b"phdr", b"pbag", b"pmod", b"pgen", b"inst", b"ibag", b"imod", b"igen", b"shdr",
    ];
    const SIZES: [usize; 9] = [
        PRESET_HEADER_BYTES,
        BAG_BYTES,
        MODULATOR_BYTES,
        GENERATOR_BYTES,
        INSTRUMENT_BYTES,
        BAG_BYTES,
        MODULATOR_BYTES,
        GENERATOR_BYTES,
        SAMPLE_HEADER_BYTES,
    ];
    let mut tables: [Option<&[u8]>; 9] = [None; 9];
    offset = 0;
    loop {
        match next_chunk(pdta, &mut offset) {
            Walk::Truncated => return Err(Sf2Error::TruncatedChunk),
            Walk::End => break,
            Walk::Got(c) => {
                if let Some(i) = IDS.iter().position(|id| **id == c.id) {
                    tables[i] = Some(c.payload);
                }
            }
        }
    }
    let mut chunks: [&[u8]; 9] = [&[]; 9];
    for (slot, table) in chunks.iter_mut().zip(tables) {
        *slot = table.ok_or(Sf2Error::MissingChunk)?;
    }
    let mut counts = [0usize; 9];
    for ((count, chunk), size) in counts.iter_mut().zip(chunks).zip(SIZES) {
        *count = record_count(chunk, size)?;
    }
    let [phdr, pbag, pmod, pgen, inst, ibag, imod, igen, shdr] = chunks;
    let [
        n_phdr,
        n_pbag,
        n_pmod,
        n_pgen,
        n_inst,
        n_ibag,
        n_imod,
        n_igen,
        n_shdr,
    ] = counts;

    out.presets = records(phdr, PRESET_HEADER_BYTES, n_phdr)
        .map(|p| PresetHeader {
            name: name_at(p),
            preset: u16_at(p, 20),
            bank: u16_at(p, 22),
            bag_index: u16_at(p, 24),
            library: u32_at(p, 26),
            genre: u32_at(p, 30),
            morphology: u32_at(p, 34),
        })
        .collect();
    out.preset_bags = records(pbag, BAG_BYTES, n_pbag).map(bag).collect();
    out.preset_modulators = records(pmod, MODULATOR_BYTES, n_pmod)
        .map(modulator)
        .collect();
    out.preset_generators = records(pgen, GENERATOR_BYTES, n_pgen)
        .map(generator)
        .collect();

    out.instruments = records(inst, INSTRUMENT_BYTES, n_inst)
        .map(|p| Instrument {
            name: name_at(p),
            bag_index: u16_at(p, 20),
        })
        .collect();
    out.instrument_bags = records(ibag, BAG_BYTES, n_ibag).map(bag).collect();
    out.instrument_modulators = records(imod, MODULATOR_BYTES, n_imod)
        .map(modulator)
        .collect();
    out.instrument_generators = records(igen, GENERATOR_BYTES, n_igen)
        .map(generator)
        .collect();

    out.sample_headers = records(shdr, SAMPLE_HEADER_BYTES, n_shdr)
        .map(|p| SampleHeader {
            name: name_at(p),
            start: u32_at(p, 20),
            end: u32_at(p, 24),
            start_loop: u32_at(p, 28),
            end_loop: u32_at(p, 32),
            sample_rate: u32_at(p, 36),
            original_pitch: u8_at(p, 40),
            pitch_correction: u8_at(p, 41) as i8,
            sample_link: u16_at(p, 42),
            sample_type: u16_at(p, 44),
        })
        .collect();

    Ok(out)
}
