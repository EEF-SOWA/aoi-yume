use crate::flatten::{LoopMode, flatten};
use crate::reader::{Sf2Error, read};

fn chunk(id: &[u8; 4], payload: &[u8]) -> Vec<u8> {
    let mut c = id.to_vec();
    c.extend((payload.len() as u32).to_le_bytes());
    c.extend(payload);
    if payload.len() % 2 == 1 {
        c.push(0);
    }
    c
}

fn list(kind: &[u8; 4], chunks: &[Vec<u8>]) -> Vec<u8> {
    let mut p = kind.to_vec();
    chunks.iter().for_each(|c| p.extend(c));
    chunk(b"LIST", &p)
}

fn name(s: &str) -> Vec<u8> {
    let mut n = s.as_bytes().to_vec();
    n.resize(20, 0);
    n
}

fn le16(v: &[u16]) -> Vec<u8> {
    v.iter().flat_map(|x| x.to_le_bytes()).collect()
}

/// One preset -> one instrument -> one sample, with the given instrument generators.
fn bank(igen: &[(u16, u16)], sample_type: u16) -> Vec<u8> {
    let mut phdr = name("P");
    phdr.extend(le16(&[0, 0, 0, 0, 0, 0, 0, 0, 0]));
    phdr.extend(name("EOP"));
    phdr.extend(le16(&[0, 0, 1, 0, 0, 0, 0, 0, 0]));
    let mut inst = name("I");
    inst.extend(le16(&[0]));
    inst.extend(name("EOI"));
    inst.extend(le16(&[1]));
    let gens: Vec<u16> = igen
        .iter()
        .flat_map(|&(o, a)| [o, a])
        .chain([0, 0])
        .collect();
    let mut shdr = name("S");
    shdr.extend(
        [0u32, 64, 8, 56, 44100]
            .iter()
            .flat_map(|x| x.to_le_bytes()),
    );
    shdr.extend([60u8, 0]);
    shdr.extend(le16(&[0, sample_type]));
    shdr.extend(vec![0u8; 46]);
    let pdta = list(
        b"pdta",
        &[
            chunk(b"phdr", &phdr),
            chunk(b"pbag", &le16(&[0, 0, 1, 0])),
            chunk(b"pmod", &[0; 10]),
            chunk(b"pgen", &le16(&[41, 0, 0, 0])),
            chunk(b"inst", &inst),
            chunk(b"ibag", &le16(&[0, 0, igen.len() as u16, 0])),
            chunk(b"imod", &[0; 10]),
            chunk(b"igen", &le16(&gens)),
            chunk(b"shdr", &shdr),
        ],
    );
    let mut body = b"sfbk".to_vec();
    body.extend(list(
        b"INFO",
        &[chunk(b"ifil", &le16(&[2, 4])), chunk(b"INAM", b"B\0")],
    ));
    body.extend(list(b"sdta", &[chunk(b"smpl", &[0; 220])]));
    body.extend(pdta);
    chunk(b"RIFF", &body)
}

#[test]
fn minimal_bank_flattens_to_one_region() {
    let data = bank(&[(43, 0x4824), (54, 1), (53, 0)], 1);
    let raw = read(&data).expect("valid bank");
    let (presets, diag) = flatten(&raw);
    assert_eq!(diag.zones_without_sample + diag.bad_bag_range, 0);
    let r = presets[0].regions[0];
    assert_eq!((r.key_low, r.key_high), (0x24, 0x48));
    assert_eq!(r.loop_mode, LoopMode::Continuous);
    assert_eq!((r.start, r.end, r.root_key), (0, 64, 60.0));
    assert_eq!(r.key_override, -1);
}

#[test]
fn rom_sample_is_skipped_and_counted() {
    let data = bank(&[(53, 0)], 0x8001);
    let (presets, diag) = flatten(&read(&data).expect("valid bank"));
    assert!(presets[0].regions.is_empty());
    assert_eq!(diag.rom_samples_skipped, 1);
}

#[test]
fn malformed_headers_return_errors() {
    assert_eq!(read(b"RIFF").err(), Some(Sf2Error::TooSmall));
    assert_eq!(read(b"RIFX\0\0\0\0sfbk").err(), Some(Sf2Error::NotRiff));
    assert_eq!(read(b"RIFF\0\0\0\0sfbx").err(), Some(Sf2Error::NotSfbk));
    let mut truncated = bank(&[(53, 0)], 1);
    truncated.truncate(40);
    assert_eq!(read(&truncated).err(), Some(Sf2Error::TruncatedChunk));
}

#[test]
fn every_truncation_is_handled() {
    let data = bank(&[(53, 0)], 1);
    for n in 0..data.len() {
        let _ = crate::dump::dump(&data[..n]);
    }
}
