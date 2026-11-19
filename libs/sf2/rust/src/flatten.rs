//! Port of `Sf2Flattener.cpp`: preset -> instrument -> sample resolved to flat regions.

use crate::reader::{Generator, RawBank};

pub const GEN_COUNT: usize = 60;

const START_ADDRS_OFFSET: usize = 0;
const END_ADDRS_OFFSET: usize = 1;
const STARTLOOP_ADDRS_OFFSET: usize = 2;
const ENDLOOP_ADDRS_OFFSET: usize = 3;
const START_ADDRS_COARSE_OFFSET: usize = 4;
const INITIAL_FILTER_FC: usize = 8;
const INITIAL_FILTER_Q: usize = 9;
const MOD_ENV_TO_PITCH: usize = 7;
const MOD_ENV_TO_FILTER_FC: usize = 11;
const END_ADDRS_COARSE_OFFSET: usize = 12;
const CHORUS_EFFECTS_SEND: usize = 15;
const REVERB_EFFECTS_SEND: usize = 16;
const PAN: usize = 17;
const DELAY_MOD_LFO: usize = 21;
const DELAY_VIB_LFO: usize = 23;
const DELAY_MOD_ENV: usize = 25;
const ATTACK_MOD_ENV: usize = 26;
const HOLD_MOD_ENV: usize = 27;
const DECAY_MOD_ENV: usize = 28;
const SUSTAIN_MOD_ENV: usize = 29;
const RELEASE_MOD_ENV: usize = 30;
const DELAY_VOL_ENV: usize = 33;
const ATTACK_VOL_ENV: usize = 34;
const HOLD_VOL_ENV: usize = 35;
const DECAY_VOL_ENV: usize = 36;
const SUSTAIN_VOL_ENV: usize = 37;
const RELEASE_VOL_ENV: usize = 38;
const INSTRUMENT: usize = 41;
const KEY_RANGE: usize = 43;
const VEL_RANGE: usize = 44;
const STARTLOOP_ADDRS_COARSE_OFFSET: usize = 45;
const KEYNUM: usize = 46;
const VELOCITY: usize = 47;
const INITIAL_ATTENUATION: usize = 48;
const ENDLOOP_ADDRS_COARSE_OFFSET: usize = 50;
const COARSE_TUNE: usize = 51;
const FINE_TUNE: usize = 52;
const SAMPLE_ID: usize = 53;
const SAMPLE_MODES: usize = 54;
const SCALE_TUNING: usize = 56;
const EXCLUSIVE_CLASS: usize = 57;
const OVERRIDING_ROOT_KEY: usize = 58;

type GenArray = [i32; GEN_COUNT];

/// `defaultGenerators()` from `Generators.h`.
fn default_generators() -> GenArray {
    let mut d = [0; GEN_COUNT];
    d[INITIAL_FILTER_FC] = 13500;
    for g in [
        DELAY_MOD_LFO,
        DELAY_VIB_LFO,
        DELAY_MOD_ENV,
        ATTACK_MOD_ENV,
        HOLD_MOD_ENV,
        DECAY_MOD_ENV,
        RELEASE_MOD_ENV,
        DELAY_VOL_ENV,
        ATTACK_VOL_ENV,
        HOLD_VOL_ENV,
        DECAY_VOL_ENV,
        RELEASE_VOL_ENV,
    ] {
        d[g] = -12000;
    }
    d[KEYNUM] = -1;
    d[VELOCITY] = -1;
    d[SCALE_TUNING] = 100;
    d[OVERRIDING_ROOT_KEY] = -1;
    d
}

fn is_forbidden_at_preset_level(oper: usize) -> bool {
    matches!(
        oper,
        START_ADDRS_OFFSET
            | END_ADDRS_OFFSET
            | STARTLOOP_ADDRS_OFFSET
            | ENDLOOP_ADDRS_OFFSET
            | START_ADDRS_COARSE_OFFSET
            | END_ADDRS_COARSE_OFFSET
            | STARTLOOP_ADDRS_COARSE_OFFSET
            | ENDLOOP_ADDRS_COARSE_OFFSET
            | KEYNUM
            | VELOCITY
            | SAMPLE_MODES
            | EXCLUSIVE_CLASS
            | OVERRIDING_ROOT_KEY
            | SAMPLE_ID
            | INSTRUMENT
    )
}

fn is_unsigned_generator(oper: usize) -> bool {
    matches!(
        oper,
        INSTRUMENT
            | SAMPLE_ID
            | KEY_RANGE
            | VEL_RANGE
            | SAMPLE_MODES
            | EXCLUSIVE_CLASS
            | INITIAL_ATTENUATION
            | SCALE_TUNING
            | INITIAL_FILTER_Q
            | CHORUS_EFFECTS_SEND
            | REVERB_EFFECTS_SEND
            | SUSTAIN_VOL_ENV
            | SUSTAIN_MOD_ENV
    )
}

fn amount_of(g: &Generator) -> i32 {
    if is_unsigned_generator(usize::from(g.oper)) {
        i32::from(g.amount_u16)
    } else {
        i32::from(g.amount_s16)
    }
}

fn timecents_to_seconds(tc: i32) -> f32 {
    2.0f32.powf((tc as f32).clamp(-12000.0, 8000.0) / 1200.0)
}

fn absolute_cents_to_hz(cents: i32) -> f32 {
    8.176f32 * 2.0f32.powf((cents as f32).clamp(1500.0, 13500.0) / 1200.0)
}

fn sustain_level_from_attenuation(cb: i32) -> f32 {
    10.0f32.powf(-(cb as f32).clamp(0.0, 1440.0) / 200.0)
}

fn sustain_level_from_decrease(tenths: i32) -> f32 {
    (1.0f32 - tenths as f32 / 1000.0).clamp(0.0, 1.0)
}

fn pan_from_tenths_of_percent(v: i32) -> f32 {
    (v as f32 / 500.0).clamp(-1.0, 1.0)
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
#[repr(u8)]
pub enum LoopMode {
    #[default]
    None = 0,
    Continuous,
    SustainThenRelease,
}

fn loop_mode_from(sample_modes: i32) -> LoopMode {
    match sample_modes & 3 {
        1 => LoopMode::Continuous,
        3 => LoopMode::SustainThenRelease,
        _ => LoopMode::None, // 0 and the reserved 2
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Envelope {
    pub delay_seconds: f32,
    pub attack_seconds: f32,
    pub hold_seconds: f32,
    pub decay_seconds: f32,
    pub sustain_level: f32,
    pub release_seconds: f32,
}

/// `x10::instrument::Region`; only fields the flattener writes matter.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Region {
    pub key_low: u8,
    pub key_high: u8,
    pub velocity_low: u8,
    pub velocity_high: u8,
    pub sample_index: u32,
    pub start: u32,
    pub end: u32,
    pub loop_start: u32,
    pub loop_end: u32,
    pub loop_mode: LoopMode,
    pub sample_rate_hz: f32,
    pub root_key: f32,
    pub tune_cents: f32,
    pub scale_tuning_cents_per_key: f32,
    pub attenuation_db: f32,
    pub pan: f32,
    pub filter_cutoff_hz: f32,
    pub filter_resonance_db: f32,
    pub volume_envelope: Envelope,
    pub modulation_envelope: Envelope,
    pub mod_env_to_pitch_cents: f32,
    pub mod_env_to_filter_cents: f32,
    pub exclusive_class: u8,
    pub key_override: i32,
    pub velocity_override: i32,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct FlatPreset {
    pub name: Vec<u8>,
    pub bank: u16,
    pub program: u16,
    pub regions: Vec<Region>,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Diagnostics {
    pub zones_without_instrument: usize,
    pub zones_without_sample: usize,
    pub bad_instrument_index: usize,
    pub bad_sample_index: usize,
    pub rom_samples_skipped: usize,
    pub empty_key_range: usize,
    pub bad_bag_range: usize,
}

#[derive(Clone, Copy)]
struct Range {
    low: i32,
    high: i32,
}

const FULL: Range = Range { low: 0, high: 127 };

#[derive(Clone, Copy)]
struct ZoneState {
    values: GenArray,
    key_range: Range,
    velocity_range: Range,
    has_instrument: bool,
    has_sample: bool,
}

impl ZoneState {
    fn instrument_defaults() -> Self {
        ZoneState {
            values: default_generators(),
            key_range: FULL,
            velocity_range: FULL,
            has_instrument: false,
            has_sample: false,
        }
    }

    /// Preset offsets start at zero, not at the generator defaults.
    fn preset_offsets() -> Self {
        ZoneState {
            values: [0; GEN_COUNT],
            ..Self::instrument_defaults()
        }
    }

    fn apply(&mut self, generators: &[Generator], preset_level: bool) {
        for g in generators {
            let oper = usize::from(g.oper);
            let Some(slot) = self.values.get_mut(oper) else {
                continue;
            };
            // Instrument and sampleID make a zone concrete, so they bypass the preset filter.
            if oper == INSTRUMENT {
                self.has_instrument = true;
                *slot = amount_of(g);
                continue;
            }
            if oper == SAMPLE_ID {
                self.has_sample = true;
                *slot = amount_of(g);
                continue;
            }
            if preset_level && is_forbidden_at_preset_level(oper) {
                continue;
            }
            if oper == KEY_RANGE {
                self.key_range = Range {
                    low: g.amount_lo.into(),
                    high: g.amount_hi.into(),
                };
                continue;
            }
            if oper == VEL_RANGE {
                self.velocity_range = Range {
                    low: g.amount_lo.into(),
                    high: g.amount_hi.into(),
                };
                continue;
            }
            *slot = amount_of(g);
        }
    }
}

fn intersect(a: Range, b: Range) -> Range {
    Range {
        low: a.low.max(b.low),
        high: a.high.min(b.high),
    }
}

/// Half-open `[first, last)` of a table, clamped to what exists.
fn slice<T>(table: &[T], first: usize, last: usize) -> &[T] {
    let first = first.min(table.len());
    let last = last.clamp(first, table.len());
    table.get(first..last).unwrap_or(&[])
}

/// Generators of zone `absolute` in a bag table, the last zone running to the end.
fn zone_generators<'g>(
    bags: &[crate::reader::Bag],
    gens: &'g [Generator],
    absolute: usize,
) -> &'g [Generator] {
    let begin = bags
        .get(absolute)
        .map_or(0, |b| usize::from(b.generator_index));
    let end = bags
        .get(absolute + 1)
        .map_or(gens.len(), |b| usize::from(b.generator_index));
    slice(gens, begin, end)
}

fn to_byte(v: i32) -> u8 {
    v.clamp(0, 127) as u8
}

fn offset_sum(fine: i32, coarse: i32) -> i64 {
    i64::from(fine) + i64::from(coarse) * 32768
}

/// Wraps above `u32::MAX` like the C++ cast; only negatives clamp to 0.
fn apply_offset(base: u32, offset: i64) -> u32 {
    let shifted = i64::from(base) + offset;
    if shifted < 0 { 0 } else { shifted as u32 }
}

/// Port of `x10::sf2::flatten`.
pub fn flatten(bank: &RawBank<'_>) -> (Vec<FlatPreset>, Diagnostics) {
    let mut diag = Diagnostics::default();
    let mut result = Vec::with_capacity(bank.presets.len());

    for (preset_index, header) in bank.presets.iter().enumerate() {
        let mut flat = FlatPreset {
            name: header.name.clone(),
            bank: header.bank,
            program: header.preset,
            regions: Vec::new(),
        };

        let first_bag = usize::from(header.bag_index);
        let last_bag = bank
            .presets
            .get(preset_index + 1)
            .map_or(bank.preset_bags.len(), |p| usize::from(p.bag_index));

        if first_bag > last_bag || first_bag > bank.preset_bags.len() {
            diag.bad_bag_range += 1;
            result.push(flat);
            continue;
        }

        let zone_count = slice(&bank.preset_bags, first_bag, last_bag).len();
        let preset_gens = |zone: usize| {
            zone_generators(&bank.preset_bags, &bank.preset_generators, first_bag + zone)
        };

        let mut preset_global = ZoneState::preset_offsets();
        let mut first_real_zone = 0;
        if zone_count > 0 {
            let mut probe = ZoneState::preset_offsets();
            probe.apply(preset_gens(0), true);
            if !probe.has_instrument {
                preset_global = probe;
                first_real_zone = 1;
            }
        }

        for zone in first_real_zone..zone_count {
            let mut preset_zone = preset_global;
            preset_zone.apply(preset_gens(zone), true);

            if !preset_zone.has_instrument {
                diag.zones_without_instrument += 1;
                continue;
            }

            // The instrument index is read from the zone's own generators, as an absolute selection.
            let instrument_index = preset_gens(zone)
                .iter()
                .rev()
                .find(|g| usize::from(g.oper) == INSTRUMENT)
                .map(|g| usize::from(g.amount_u16));

            let Some((instrument_index, instrument)) =
                instrument_index.and_then(|i| bank.instruments.get(i).map(|h| (i, h)))
            else {
                diag.bad_instrument_index += 1;
                continue;
            };

            let first_ibag = usize::from(instrument.bag_index);
            let last_ibag = bank
                .instruments
                .get(instrument_index + 1)
                .map_or(bank.instrument_bags.len(), |h| usize::from(h.bag_index));

            if first_ibag > last_ibag || first_ibag > bank.instrument_bags.len() {
                diag.bad_bag_range += 1;
                continue;
            }

            let izone_count = slice(&bank.instrument_bags, first_ibag, last_ibag).len();
            let inst_gens = |zone: usize| {
                zone_generators(
                    &bank.instrument_bags,
                    &bank.instrument_generators,
                    first_ibag + zone,
                )
            };

            let mut instrument_global = ZoneState::instrument_defaults();
            let mut first_real_izone = 0;
            if izone_count > 0 {
                let mut probe = ZoneState::instrument_defaults();
                probe.apply(inst_gens(0), false);
                if !probe.has_sample {
                    instrument_global = probe;
                    first_real_izone = 1;
                }
            }

            for izone in first_real_izone..izone_count {
                let mut resolved = instrument_global;
                resolved.apply(inst_gens(izone), false);

                if !resolved.has_sample {
                    diag.zones_without_sample += 1;
                    continue;
                }

                let sample_index = resolved.values[SAMPLE_ID];
                let Some(sample) = usize::try_from(sample_index)
                    .ok()
                    .and_then(|i| bank.sample_headers.get(i))
                else {
                    diag.bad_sample_index += 1;
                    continue;
                };

                if sample.is_rom() {
                    diag.rom_samples_skipped += 1;
                    continue;
                }

                let keys = intersect(resolved.key_range, preset_zone.key_range);
                let vels = intersect(resolved.velocity_range, preset_zone.velocity_range);
                if keys.low > keys.high || vels.low > vels.high {
                    diag.empty_key_range += 1;
                    continue;
                }

                // Preset generators are offsets on top of the instrument's values.
                let mut c = resolved.values;
                for (oper, (v, p)) in c.iter_mut().zip(preset_zone.values).enumerate() {
                    if !is_forbidden_at_preset_level(oper) {
                        *v += p;
                    }
                }

                let root_override = resolved.values[OVERRIDING_ROOT_KEY];
                let root_key = if root_override >= 0 {
                    root_override as f32
                } else if sample.original_pitch > 127 {
                    60.0
                } else {
                    f32::from(sample.original_pitch)
                };

                flat.regions.push(Region {
                    key_low: to_byte(keys.low),
                    key_high: to_byte(keys.high),
                    velocity_low: to_byte(vels.low),
                    velocity_high: to_byte(vels.high),
                    sample_index: sample_index as u32,
                    sample_rate_hz: sample.sample_rate as f32,
                    start: apply_offset(
                        sample.start,
                        offset_sum(c[START_ADDRS_OFFSET], c[START_ADDRS_COARSE_OFFSET]),
                    ),
                    end: apply_offset(
                        sample.end,
                        offset_sum(c[END_ADDRS_OFFSET], c[END_ADDRS_COARSE_OFFSET]),
                    ),
                    loop_start: apply_offset(
                        sample.start_loop,
                        offset_sum(c[STARTLOOP_ADDRS_OFFSET], c[STARTLOOP_ADDRS_COARSE_OFFSET]),
                    ),
                    loop_end: apply_offset(
                        sample.end_loop,
                        offset_sum(c[ENDLOOP_ADDRS_OFFSET], c[ENDLOOP_ADDRS_COARSE_OFFSET]),
                    ),
                    loop_mode: loop_mode_from(c[SAMPLE_MODES]),
                    root_key,
                    tune_cents: c[COARSE_TUNE] as f32 * 100.0
                        + c[FINE_TUNE] as f32
                        + f32::from(sample.pitch_correction),
                    scale_tuning_cents_per_key: c[SCALE_TUNING] as f32,
                    attenuation_db: c[INITIAL_ATTENUATION] as f32 / 10.0,
                    pan: pan_from_tenths_of_percent(c[PAN]),
                    filter_cutoff_hz: absolute_cents_to_hz(c[INITIAL_FILTER_FC]),
                    filter_resonance_db: c[INITIAL_FILTER_Q] as f32 / 10.0,
                    volume_envelope: Envelope {
                        delay_seconds: timecents_to_seconds(c[DELAY_VOL_ENV]),
                        attack_seconds: timecents_to_seconds(c[ATTACK_VOL_ENV]),
                        hold_seconds: timecents_to_seconds(c[HOLD_VOL_ENV]),
                        decay_seconds: timecents_to_seconds(c[DECAY_VOL_ENV]),
                        sustain_level: sustain_level_from_attenuation(c[SUSTAIN_VOL_ENV]),
                        release_seconds: timecents_to_seconds(c[RELEASE_VOL_ENV]),
                    },
                    modulation_envelope: Envelope {
                        delay_seconds: timecents_to_seconds(c[DELAY_MOD_ENV]),
                        attack_seconds: timecents_to_seconds(c[ATTACK_MOD_ENV]),
                        hold_seconds: timecents_to_seconds(c[HOLD_MOD_ENV]),
                        decay_seconds: timecents_to_seconds(c[DECAY_MOD_ENV]),
                        sustain_level: sustain_level_from_decrease(c[SUSTAIN_MOD_ENV]),
                        release_seconds: timecents_to_seconds(c[RELEASE_MOD_ENV]),
                    },
                    mod_env_to_pitch_cents: c[MOD_ENV_TO_PITCH] as f32,
                    mod_env_to_filter_cents: c[MOD_ENV_TO_FILTER_FC] as f32,
                    exclusive_class: resolved.values[EXCLUSIVE_CLASS].clamp(0, 255) as u8,
                    key_override: resolved.values[KEYNUM],
                    velocity_override: resolved.values[VELOCITY],
                });
            }
        }

        result.push(flat);
    }

    (result, diag)
}
