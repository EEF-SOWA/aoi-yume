//! Canonical text dump shared with `test_sf2_rust_parity.cpp`; both sides must print the same bytes.

use std::fmt::Write;

use crate::flatten::{Envelope, flatten};
use crate::reader::read;

fn hex(name: &[u8]) -> String {
    if name.is_empty() {
        return "-".into();
    }
    name.iter().fold(String::new(), |mut s, b| {
        let _ = write!(s, "{b:02x}");
        s
    })
}

fn env(s: &mut String, e: &Envelope) {
    for v in [
        e.delay_seconds,
        e.attack_seconds,
        e.hold_seconds,
        e.decay_seconds,
        e.sustain_level,
        e.release_seconds,
    ] {
        let _ = write!(s, " {:08x}", v.to_bits());
    }
}

/// Offset of `part` inside `whole`, 0 when `part` is empty.
fn view(whole: &[u8], part: &[u8]) -> (usize, usize) {
    if part.is_empty() {
        return (0, 0);
    }
    (part.len(), part.as_ptr() as usize - whole.as_ptr() as usize)
}

/// Reads and flattens `data`, then prints every field. On error only the code is printed.
pub fn dump(data: &[u8]) -> String {
    let bank = match read(data) {
        Ok(bank) => bank,
        Err(e) => return format!("err {}\n", e as i32),
    };
    let mut s = String::new();
    // `let _ =`: writing to a String cannot fail.
    let _ = writeln!(s, "ok\nver {} {}", bank.version_major, bank.version_minor);
    let _ = writeln!(s, "isng {}", hex(&bank.sound_engine));
    let _ = writeln!(s, "inam {}", hex(&bank.name));
    let _ = writeln!(s, "irom {}", hex(&bank.rom_name));
    let (len, off) = view(data, bank.sample_data);
    let _ = writeln!(s, "smpl {len} {off}");
    let (len, off) = view(data, bank.sample_data24);
    let _ = writeln!(s, "sm24 {len} {off}");

    for p in &bank.presets {
        let _ = writeln!(
            s,
            "phdr {} {} {} {} {} {} {}",
            hex(&p.name),
            p.preset,
            p.bank,
            p.bag_index,
            p.library,
            p.genre,
            p.morphology
        );
    }
    let tables = [
        (
            "pbag",
            &bank.preset_bags,
            "pmod",
            &bank.preset_modulators,
            "pgen",
            &bank.preset_generators,
        ),
        (
            "ibag",
            &bank.instrument_bags,
            "imod",
            &bank.instrument_modulators,
            "igen",
            &bank.instrument_generators,
        ),
    ];
    for (bag_id, bags, mod_id, mods, gen_id, gens) in tables {
        for b in bags {
            let _ = writeln!(s, "{bag_id} {} {}", b.generator_index, b.modulator_index);
        }
        for m in mods {
            let _ = writeln!(
                s,
                "{mod_id} {} {} {} {} {}",
                m.source_oper, m.destination_oper, m.amount, m.amount_source_oper, m.transform_oper
            );
        }
        for g in gens {
            let _ = writeln!(
                s,
                "{gen_id} {} {} {} {} {}",
                g.oper, g.amount_u16, g.amount_s16, g.amount_lo, g.amount_hi
            );
        }
        if bag_id == "pbag" {
            for i in &bank.instruments {
                let _ = writeln!(s, "inst {} {}", hex(&i.name), i.bag_index);
            }
        }
    }
    for h in &bank.sample_headers {
        let _ = writeln!(
            s,
            "shdr {} {} {} {} {} {} {} {} {} {}",
            hex(&h.name),
            h.start,
            h.end,
            h.start_loop,
            h.end_loop,
            h.sample_rate,
            h.original_pitch,
            h.pitch_correction,
            h.sample_link,
            h.sample_type
        );
    }

    let (presets, d) = flatten(&bank);
    let _ = writeln!(
        s,
        "diag {} {} {} {} {} {} {}",
        d.zones_without_instrument,
        d.zones_without_sample,
        d.bad_instrument_index,
        d.bad_sample_index,
        d.rom_samples_skipped,
        d.empty_key_range,
        d.bad_bag_range
    );
    for p in &presets {
        let _ = writeln!(
            s,
            "preset {} {} {} {}",
            hex(&p.name),
            p.bank,
            p.program,
            p.regions.len()
        );
        for r in &p.regions {
            let _ = write!(
                s,
                "region {} {} {} {} {} {} {} {} {} {}",
                r.key_low,
                r.key_high,
                r.velocity_low,
                r.velocity_high,
                r.sample_index,
                r.start,
                r.end,
                r.loop_start,
                r.loop_end,
                r.loop_mode as u8
            );
            for v in [
                r.sample_rate_hz,
                r.root_key,
                r.tune_cents,
                r.scale_tuning_cents_per_key,
                r.attenuation_db,
                r.pan,
                r.filter_cutoff_hz,
                r.filter_resonance_db,
            ] {
                let _ = write!(s, " {:08x}", v.to_bits());
            }
            env(&mut s, &r.volume_envelope);
            env(&mut s, &r.modulation_envelope);
            let _ = writeln!(
                s,
                " {:08x} {:08x} {} {} {}",
                r.mod_env_to_pitch_cents.to_bits(),
                r.mod_env_to_filter_cents.to_bits(),
                r.exclusive_class,
                r.key_override,
                r.velocity_override
            );
        }
    }
    s
}
