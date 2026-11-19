// Parity of the Rust port (libs/sf2/rust) with the C++ reader and flattener.
// Both sides print the same canonical dump (see rust/src/dump.rs); every case
// must match byte for byte, and the corpus must reach every outcome.

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <random>
#include <span>
#include <string>
#include <vector>

#include "support/Sf2Builder.h"
#include "x10/sf2/Sf2Flattener.h"
#include "x10/sf2/Sf2Reader.h"
#include "x10_sf2_rs.h"

using namespace x10::sf2;
using namespace x10::sf2::test;

namespace
{

using Bytes = std::vector<std::byte>;

void put (std::string& s, const char* format, auto... args)
{
    std::array<char, 128> buffer {};
    const int n = std::snprintf (buffer.data(), buffer.size(), format, args...);
    s.append (buffer.data(), static_cast<std::size_t> (n));
}

[[nodiscard]] std::string hex (const std::string& name)
{
    if (name.empty())
        return "-";
    std::string out;
    for (char c : name)
        put (out, "%02x", static_cast<unsigned> (static_cast<unsigned char> (c)));
    return out;
}

void putFloat (std::string& s, float v)
{
    put (s, " %08x", static_cast<unsigned> (std::bit_cast<std::uint32_t> (v)));
}

void putEnvelope (std::string& s, const x10::instrument::Envelope& e)
{
    for (float v : { e.delaySeconds, e.attackSeconds, e.holdSeconds, e.decaySeconds, e.sustainLevel, e.releaseSeconds })
        putFloat (s, v);
}

void putView (std::string& s, const char* id, std::span<const std::byte> whole, std::span<const std::byte> part)
{
    if (part.empty())
        put (s, "%s 0 0\n", id);
    else
        put (s, "%s %zu %zu\n", id, part.size(), static_cast<std::size_t> (part.data() - whole.data()));
}

/** Same format as rust/src/dump.rs. */
[[nodiscard]] std::string cppDump (const Bytes& data, Sf2Error& error, std::size_t& regionCount, FlattenDiagnostics& diag)
{
    const std::span<const std::byte> whole { data };
    RawBank bank;
    error = read (whole, bank);
    regionCount = 0;
    diag = {};

    std::string s;
    if (error != Sf2Error::ok)
    {
        put (s, "err %d\n", static_cast<int> (error));
        return s;
    }

    put (s, "ok\nver %u %u\n", unsigned { bank.version.major }, unsigned { bank.version.minor });
    put (s, "isng %s\n", hex (bank.soundEngine).c_str());
    put (s, "inam %s\n", hex (bank.name).c_str());
    put (s, "irom %s\n", hex (bank.romName).c_str());
    putView (s, "smpl", whole, bank.sampleData);
    putView (s, "sm24", whole, bank.sampleData24);

    for (const auto& p : bank.presets)
        put (s, "phdr %s %u %u %u %u %u %u\n", hex (p.name).c_str(), unsigned { p.preset }, unsigned { p.bank },
             unsigned { p.bagIndex }, p.library, p.genre, p.morphology);

    auto putTables = [&s] (const char* bagId, const std::vector<Bag>& bags,
                           const char* modId, const std::vector<Modulator>& mods,
                           const char* genId, const std::vector<Generator>& gens)
    {
        for (const auto& b : bags)
            put (s, "%s %u %u\n", bagId, unsigned { b.generatorIndex }, unsigned { b.modulatorIndex });
        for (const auto& m : mods)
            put (s, "%s %u %u %d %u %u\n", modId, unsigned { m.sourceOper }, unsigned { m.destinationOper },
                 int { m.amount }, unsigned { m.amountSourceOper }, unsigned { m.transformOper });
        for (const auto& g : gens)
            put (s, "%s %u %u %d %u %u\n", genId, unsigned { g.oper }, unsigned { g.amountU16 },
                 int { g.amountS16 }, unsigned { g.amountLo }, unsigned { g.amountHi });
    };

    putTables ("pbag", bank.presetBags, "pmod", bank.presetModulators, "pgen", bank.presetGenerators);
    for (const auto& i : bank.instruments)
        put (s, "inst %s %u\n", hex (i.name).c_str(), unsigned { i.bagIndex });
    putTables ("ibag", bank.instrumentBags, "imod", bank.instrumentModulators, "igen", bank.instrumentGenerators);

    for (const auto& h : bank.sampleHeaders)
        put (s, "shdr %s %u %u %u %u %u %u %d %u %u\n", hex (h.name).c_str(), h.start, h.end, h.startLoop,
             h.endLoop, h.sampleRate, unsigned { h.originalPitch }, int { h.pitchCorrection },
             unsigned { h.sampleLink }, unsigned { h.sampleType });

    const auto presets = flatten (bank, diag);
    put (s, "diag %zu %zu %zu %zu %zu %zu %zu\n", diag.zonesWithoutInstrument, diag.zonesWithoutSample,
         diag.badInstrumentIndex, diag.badSampleIndex, diag.romSamplesSkipped, diag.emptyKeyRange, diag.badBagRange);

    for (const auto& p : presets)
    {
        put (s, "preset %s %u %u %zu\n", hex (p.name).c_str(), unsigned { p.bank }, unsigned { p.program }, p.regions.size());
        regionCount += p.regions.size();

        for (const auto& r : p.regions)
        {
            put (s, "region %u %u %u %u %u %u %u %u %u %u", unsigned { r.keyLow }, unsigned { r.keyHigh },
                 unsigned { r.velocityLow }, unsigned { r.velocityHigh }, r.sampleIndex, r.start, r.end,
                 r.loopStart, r.loopEnd, static_cast<unsigned> (r.loopMode));
            for (float v : { r.sampleRateHz, r.rootKey, r.tuneCents, r.scaleTuningCentsPerKey, r.attenuationDb,
                             r.pan, r.filterCutoffHz, r.filterResonanceDb })
                putFloat (s, v);
            putEnvelope (s, r.volumeEnvelope);
            putEnvelope (s, r.modulationEnvelope);
            putFloat (s, r.modEnvToPitchCents);
            putFloat (s, r.modEnvToFilterCents);
            put (s, " %u %d %d\n", unsigned { r.exclusiveClass }, r.keyOverride, r.velocityOverride);
        }
    }
    return s;
}

[[nodiscard]] std::string rustDump (const Bytes& data)
{
    const auto* p = reinterpret_cast<const std::uint8_t*> (data.data());
    std::string out (x10_sf2_rs_dump (p, data.size(), nullptr, 0), '\0');
    const auto n = x10_sf2_rs_dump (p, data.size(), out.data(), out.size());
    out.resize (n);
    return out;
}

// ---------------------------------------------------------------- corpus

struct Rng
{
    std::mt19937 engine;

    std::uint32_t below (std::size_t n) { return std::uniform_int_distribution<std::uint32_t> { 0, static_cast<std::uint32_t> (n - 1) } (engine); }
    bool chance (std::uint32_t percent) { return below (100) < percent; }
    std::uint8_t byte() { return static_cast<std::uint8_t> (below (256)); }

    std::uint16_t amount()
    {
        static constexpr std::array<std::uint16_t, 8> edges { 0, 1, 0x7fff, 0x8000, 0xffff, 127, 128, 255 };
        if (chance (40))
            return edges[below (edges.size())];
        if (chance (50))
            return static_cast<std::uint16_t> (below (0x10000));
        return static_cast<std::uint16_t> (signedAmount (static_cast<std::int16_t> (static_cast<int> (below (24001)) - 12000)));
    }
};

[[nodiscard]] std::string randomName (Rng& rng)
{
    std::string name;
    const auto length = rng.below (24); // over 20 is cut by name20
    for (std::uint32_t i = 0; i < length; ++i)
        name.push_back (static_cast<char> (rng.chance (15) ? ' ' : static_cast<char> (rng.below (255) + 1)));
    return name;
}

[[nodiscard]] BuilderZone randomZone (Rng& rng, std::uint16_t concreteOper, std::uint32_t targets)
{
    BuilderZone zone;
    const auto count = rng.below (7);
    for (std::uint32_t i = 0; i < count; ++i)
    {
        const auto oper = static_cast<std::uint16_t> (rng.chance (90) ? rng.below (61) : rng.below (0x10000));
        zone.generators.push_back ({ oper, rng.amount() });
    }
    if (rng.chance (80))
        zone.generators.push_back ({ concreteOper, static_cast<std::uint16_t> (rng.below (targets + 2)) });
    return zone;
}

[[nodiscard]] Sf2Builder randomBuilder (Rng& rng)
{
    Sf2Builder b;
    b.versionMajor = rng.chance (95) ? std::uint16_t { 2 } : static_cast<std::uint16_t> (rng.below (4));
    b.versionMinor = static_cast<std::uint16_t> (rng.below (5));
    b.bankName = randomName (rng);
    b.soundEngine = randomName (rng);
    b.sampleFrames = rng.below (80);
    b.include24Bit = rng.chance (30);
    b.includeInfoList = rng.chance (98);
    b.includeSdtaList = rng.chance (95);
    b.includePdtaList = rng.chance (98);
    b.oddLengthInfoChunk = rng.chance (20);

    static constexpr std::array<const char*, 9> ids { "phdr", "pbag", "pmod", "pgen", "inst", "ibag", "imod", "igen", "shdr" };
    if (rng.chance (3)) b.omitPdtaChunk = ids[rng.below (ids.size())];
    if (rng.chance (3)) b.emptyPdtaChunk = ids[rng.below (ids.size())];
    if (rng.chance (3)) b.misalignPdtaChunk = ids[rng.below (ids.size())];

    const auto sampleCount = rng.below (5);
    for (std::uint32_t i = 0; i < sampleCount; ++i)
    {
        static constexpr std::array<std::uint16_t, 9> types { 1, 2, 4, 8, 0x8001, 0x8002, 0x8004, 0x8008, 0 };
        BuilderSample s;
        s.name = randomName (rng);
        s.start = rng.chance (80) ? rng.below (64) : static_cast<std::uint32_t> (rng.engine());
        s.end = rng.chance (80) ? rng.below (128) : static_cast<std::uint32_t> (rng.engine());
        s.loopStart = rng.below (128);
        s.loopEnd = rng.chance (90) ? rng.below (128) : 0xffffffffu;
        s.sampleRate = rng.chance (80) ? 44100u : static_cast<std::uint32_t> (rng.engine());
        s.originalPitch = rng.byte();
        s.pitchCorrection = static_cast<std::int8_t> (rng.byte());
        s.sampleLink = static_cast<std::uint16_t> (rng.below (4));
        s.sampleType = types[rng.below (types.size())];
        b.samples.push_back (s);
    }

    const auto instrumentCount = rng.below (4);
    for (std::uint32_t i = 0; i < instrumentCount; ++i)
    {
        BuilderInstrument inst;
        inst.name = randomName (rng);
        const auto zones = rng.below (5);
        for (std::uint32_t z = 0; z < zones; ++z)
            inst.zones.push_back (randomZone (rng, 53, sampleCount));
        b.instruments.push_back (inst);
    }

    const auto presetCount = rng.below (4);
    for (std::uint32_t i = 0; i < presetCount; ++i)
    {
        BuilderPreset preset;
        preset.name = randomName (rng);
        preset.bank = static_cast<std::uint16_t> (rng.below (130));
        preset.program = static_cast<std::uint16_t> (rng.below (130));
        const auto zones = rng.below (5);
        for (std::uint32_t z = 0; z < zones; ++z)
            preset.zones.push_back (randomZone (rng, 41, instrumentCount));
        b.presets.push_back (preset);
    }
    return b;
}

/** Offset of the pdta list content, or 0 when there is none. */
[[nodiscard]] std::size_t pdtaStart (const Bytes& data)
{
    for (std::size_t i = 0; i + 4 <= data.size(); ++i)
        if (data[i] == std::byte { 'p' } && data[i + 1] == std::byte { 'd' }
            && data[i + 2] == std::byte { 't' } && data[i + 3] == std::byte { 'a' })
            return i + 4;
    return 0;
}

void flip (Rng& rng, Bytes& data, std::size_t from)
{
    if (from >= data.size())
        return;
    const auto span = static_cast<std::uint32_t> (data.size() - from);
    const auto flips = 1 + rng.below (4);
    for (std::uint32_t i = 0; i < flips; ++i)
        data[from + rng.below (span)] = std::byte { rng.byte() };
}

void append (Bytes& data, const Bytes& extra) { data.insert (data.end(), extra.begin(), extra.end()); }

[[nodiscard]] Bytes chunkOf (std::string_view id, std::initializer_list<std::uint8_t> payload)
{
    Bytes bytes;
    for (auto b : payload)
        bytes.push_back (std::byte { b });
    return makeChunk (id, bytes);
}

/** Streams the builder cannot emit. */
[[nodiscard]] std::vector<Bytes> handBuilt()
{
    const Bytes base = Sf2Builder {}.build();
    std::vector<Bytes> cases;

    auto with = [&] (auto edit)
    {
        Bytes copy = base;
        edit (copy);
        cases.push_back (copy);
    };

    // A later LIST replaces an earlier one of the same type.
    with ([] (Bytes& d) { append (d, makeList ("INFO", { chunkOf ("ifil", { 2, 0, 1, 0 }), chunkOf ("irom", { 'R', 'O', 'M', 0 }),
                                                          chunkOf ("isng", { 'E', 'M', 'U' }) })); });
    with ([] (Bytes& d) { append (d, makeList ("INFO", { chunkOf ("INAM", { 'x', 0 }) })); });      // no ifil
    with ([] (Bytes& d) { append (d, makeList ("INFO", {})); });                                     // empty INFO
    with ([] (Bytes& d) { append (d, chunkOf ("LIST", { 'p', 'd' })); });                           // LIST under 4 bytes
    with ([] (Bytes& d) { append (d, makeList ("sdta", { chunkOf ("smpl", { 1, 2, 3 }) })); });     // odd smpl
    with ([] (Bytes& d) { append (d, makeList ("sdta", { chunkOf ("smpl", { 1, 2, 3, 4 }), chunkOf ("sm24", { 9, 9 }) })); });
    with ([] (Bytes& d) { append (d, makeList ("sdta", { chunkOf ("smpl", { 1, 2, 3, 4, 5, 6 }), chunkOf ("sm24", { 9 }) })); });
    with ([] (Bytes& d) { append (d, makeList ("sdta", {})); });
    for (std::uint8_t slack = 1; slack < 8; ++slack)
        with ([slack] (Bytes& d) { d.insert (d.end(), slack, std::byte { 0x5a }); });
    with ([] (Bytes& d) {                                                                            // odd final chunk, no pad
        for (auto b : { 'J', 'U', 'N', 'K' }) d.push_back (std::byte { static_cast<std::uint8_t> (b) });
        for (auto b : { 3, 0, 0, 0, 1, 2, 3 }) d.push_back (std::byte { static_cast<std::uint8_t> (b) });
    });
    with ([] (Bytes& d) { d[4] = std::byte { 0xff }; d[5] = std::byte { 0xff }; });                  // wrong RIFF size

    Sf2Builder names;
    names.samples.push_back (BuilderSample { .name = "twenty bytes exactly" });
    names.instruments.push_back (BuilderInstrument { .name = "trailing   ", .zones = { BuilderZone { { { 53, 0 } } } } });
    names.presets.push_back (BuilderPreset { .name = "\xff\x80 high", .zones = { BuilderZone { { { 41, 0 } } } } });
    cases.push_back (names.build());

    return cases;
}

} // namespace

TEST_CASE ("Rust port matches the C++ reader and flattener", "[sf2][rust]")
{
    std::vector<Bytes> corpus = handBuilt();

    const Bytes small = Sf2Builder {}.build();
    for (std::size_t n = 0; n <= small.size(); ++n)
        corpus.emplace_back (small.begin(), small.begin() + static_cast<std::ptrdiff_t> (n));

    constexpr std::uint32_t seed = 20261119;
    Rng rng { std::mt19937 { seed } };
    for (int i = 0; i < 4000; ++i)
    {
        const Bytes bank = randomBuilder (rng).build();
        corpus.push_back (bank);

        for (int m = 0; m < 3; ++m)
        {
            Bytes mutated = bank;
            flip (rng, mutated, pdtaStart (mutated)); // keeps the parse ok more often
            corpus.push_back (mutated);
        }

        Bytes anywhere = bank;
        flip (rng, anywhere, 0);
        corpus.push_back (anywhere);
    }

    std::map<int, std::size_t> outcomes;
    FlattenDiagnostics reached;
    std::size_t okWithRegions = 0, mismatches = 0;

    for (std::size_t i = 0; i < corpus.size(); ++i)
    {
        Sf2Error error {};
        std::size_t regions = 0;
        FlattenDiagnostics diag;
        const auto expected = cppDump (corpus[i], error, regions, diag);
        const auto actual = rustDump (corpus[i]);

        ++outcomes[static_cast<int> (error)];
        okWithRegions += (regions > 0) ? 1u : 0u;
        reached.zonesWithoutInstrument += diag.zonesWithoutInstrument;
        reached.zonesWithoutSample += diag.zonesWithoutSample;
        reached.badInstrumentIndex += diag.badInstrumentIndex;
        reached.badSampleIndex += diag.badSampleIndex;
        reached.romSamplesSkipped += diag.romSamplesSkipped;
        reached.emptyKeyRange += diag.emptyKeyRange;
        reached.badBagRange += diag.badBagRange;

        if (expected != actual && mismatches++ == 0)
        {
            const auto path = "sf2_parity_fail_" + std::to_string (i) + ".sf2";
            std::ofstream (path, std::ios::binary).write (reinterpret_cast<const char*> (corpus[i].data()),
                                                          static_cast<std::streamsize> (corpus[i].size()));
            std::size_t line = 0, at = 0;
            while (at < expected.size() && at < actual.size() && expected[at] == actual[at])
                line += (expected[at++] == '\n') ? 1u : 0u;
            const auto lineOf = [at] (const std::string& s)
            {
                const auto begin = s.rfind ('\n', at == 0 ? 0 : at - 1);
                const auto from = (begin == std::string::npos || at == 0) ? 0 : begin + 1;
                return s.substr (from, s.find ('\n', from) - from);
            };
            UNSCOPED_INFO ("case " << i << " (seed " << seed << ") saved to " << path << ", line " << line
                                   << "\n  C++:  " << lineOf (expected) << "\n  Rust: " << lineOf (actual));
        }
    }

    std::string histogram;
    for (const auto& [code, count] : outcomes)
        histogram += std::string (toString (static_cast<Sf2Error> (code))) + "=" + std::to_string (count) + "; ";
    UNSCOPED_INFO ("cases " << corpus.size() << ", ok with regions " << okWithRegions << ", outcomes: " << histogram);

    CHECK (mismatches == 0);

    // The corpus must reach every outcome, or matching proves little.
    // missingSdtaList is never returned by the C++ reader, so it is not required.
    for (auto error : { Sf2Error::ok, Sf2Error::tooSmall, Sf2Error::notRiff, Sf2Error::notSfbk, Sf2Error::truncatedChunk,
                        Sf2Error::missingInfoList, Sf2Error::missingPdtaList, Sf2Error::missingChunk, Sf2Error::badVersion,
                        Sf2Error::badRecordSize, Sf2Error::emptyRecordTable, Sf2Error::inconsistentSampleData })
    {
        INFO ("unreached: " << toString (error));
        CHECK (outcomes[static_cast<int> (error)] > 0);
    }
    CHECK (okWithRegions >= 1000);
    CHECK (reached.zonesWithoutInstrument > 0);
    CHECK (reached.zonesWithoutSample > 0);
    CHECK (reached.badInstrumentIndex > 0);
    CHECK (reached.badSampleIndex > 0);
    CHECK (reached.romSamplesSkipped > 0);
    CHECK (reached.emptyKeyRange > 0);
    CHECK (reached.badBagRange > 0);

    // Print the coverage line even on success.
    WARN ("cases " << corpus.size() << ", mismatches " << mismatches << ", ok with regions " << okWithRegions
                   << ", outcomes: " << histogram);
}
