#include "faultmine/fault_catalogue.hpp"
#include "faultmine/research_recipes.hpp"
#include "faultmine/score.hpp"
#include "faultmine/source_lab.hpp"
#include "faultmine/temporal.hpp"

#include <array>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace faultmine::core;
int failures{};

void expect(const bool condition, const char* message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}

void actual_macro_contracts() {
    const auto registry = make_default_fault_registry();
    const RootSeed seed{0xf001cafe12345678ULL};
    const std::vector<std::string_view> names{"wavelet-tide", "predictor-bloom", "chroma-rift", "contour-river"};
    expect(wave2_macro_names() == names, "the complete wave2 macro catalogue is exercised");
    expect(!expand_wave2_macro("unknown-wave2-composition", seed), "unrecognized macro is rejected");
    for (const auto pattern : {"relay-garden", "glyph-grid", "test-chart"}) {
        const auto generated = generate_source({pattern, 31U, 19U, seed});
        if (!generated.ok()) throw std::runtime_error(generated.error->message);
        const auto& source = *generated.image;
        const auto source_id = source_identity_hex(source);
        for (const auto name : names) {
            const auto expanded = expand_wave2_macro(name, seed);
            if (!expanded) throw std::runtime_error("declared macro failed to expand");
            const auto& genome = *expanded;
            expect(genome.root_seed == seed, "macro preserves explicit root seed");
            std::set<std::string> instances;
            for (const auto& op : genome.operators) instances.insert(op.instance_id.to_string());
            expect(instances.size() == genome.operators.size(), "macro expands to distinct explicit operator instances");
            const auto text = serialize_canonical_genome(genome);
            const auto reparsed = parse_genome(text, registry.schema_registry());
            expect(reparsed.ok() && *reparsed.genome == genome, "ordinary canonical genome retains every macro parameter");
            const auto repeated = expand_wave2_macro(name, seed);
            expect(repeated && serialize_canonical_genome(*repeated) == text, "macro expansion has no process or call-order state");

            std::vector<ImageBuffer> frames;
            const auto stream = render_pipeline_sequence(source, genome, registry, 0U, 8U,
                [&](const std::uint64_t frame, const ImageBuffer& image) {
                    expect(frame == frames.size(), "macro sequence delivers explicit increasing semantic frames");
                    expect(!validate_canonical_image(image) && image.width == source.width && image.height == source.height,
                        "every complete macro renders canonical canvas-preserving RGBA");
                    frames.push_back(image);
                    return true;
                });
            if (!stream.ok()) throw std::runtime_error(std::string{name} + ": " + stream.error->message);
            expect(stream.delivered_frames == 8U && frames.size() == 8U, "every macro reaches its delayed channel-history frame");
            const auto direct = render_pipeline_at_frame(source, genome, registry, 7U);
            expect(direct.ok() && *direct.image == frames.back(), "macro random access equals complete finite-history replay");
            expect(temporal_frame_identity_hex(source_id, genome, 0U, frames.front()) !=
                temporal_frame_identity_hex(source_id, genome, 7U, frames.back()), "explicit frame identity distinguishes semantic time even for a static composition");

            Score score;
            score.frame_count = 8U;
            score.sources.push_back({source_id, source.width, source.height});
            score.keyframes.push_back({0U, genome, ScoreTransition::hold});
            const std::array bank{source};
            const auto scored = render_score_at_frame(score, bank, registry, 7U);
            expect(scored.ok() && *scored.image == frames.back(), "held authored score preserves each macro's legacy canonical pixels and history");
            expect(scored.ok() && scored.receipt->source_identity == source_id &&
                scored.receipt->genome_identity == genome_identity_hex(genome), "score receipt retains the actual normalized source and expanded genome identities");
        }
    }
    const auto singleton = generate_source({"relay-garden", 1U, 1U, seed});
    if (!singleton.ok()) throw std::runtime_error(singleton.error->message);
    for (const auto name : names) {
        const auto genome = expand_wave2_macro(name, seed);
        const auto result = render_pipeline_at_frame(*singleton.image, *genome, registry, 7U);
        expect(result.ok() && result.image->bytes.size() == 4U, "all complete macros have bounded singleton-canvas meanings");
    }
}
}  // namespace

int main() {
    try { actual_macro_contracts(); }
    catch (const std::exception& error) { ++failures; std::cerr << error.what() << '\n'; }
    if (failures == 0) std::cout << "All wave2 macros passed canonical rendering, source identity, score and finite-history replay checks\n";
    return failures == 0 ? 0 : 1;
}
