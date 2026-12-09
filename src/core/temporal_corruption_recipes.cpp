#include "faultmine/temporal_corruption_recipes.hpp"

#include "faultmine/renaissance.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>

namespace faultmine::core {

std::vector<std::string_view> temporal_corruption_macro_names() {
    return {"excitable-glass", "memory-erosion", "refractory-orchard",
        "reconstruction-front", "bitplane-tide", "raster-relapse"};
}

std::optional<Genome> expand_temporal_corruption_macro(
    const std::string_view name, const RootSeed seed) {
    Genome genome;
    genome.root_seed = seed;
    const auto append = [&](const std::string_view type) -> OperatorInstance& {
        const auto id = derive_instance_id(seed, {stable_tag_hash(name), 2U},
            "temporal-corruption-macro-v1", genome.operators.size());
        auto instance = make_renaissance_operator(type, id);
        if (!instance) throw std::logic_error("temporal composition references an unknown operator");
        genome.operators.push_back(std::move(*instance));
        return genome.operators.back();
    };
    using U = std::uint64_t;
    using I = std::int64_t;
    using S = std::string;
    if (name == "excitable-glass") {
        auto& pages = append("fault.address-fracture");
        pages.parameters["page_log2"] = U{4};
        pages.parameters["levels"] = U{3};
        pages.parameters["fracture_256"] = U{80};
        pages.parameters["gate"] = S{"luma-high"};
        pages.parameters["threshold"] = U{144};
        auto& field = append("temporal.excitable-fracture");
        field.parameters["spread_pixels"] = U{3};
        field.parameters["seed_x_256"] = U{64};
        field.parameters["recovery_256"] = U{32};
        field.parameters["xor_mask"] = U{32};
    } else if (name == "memory-erosion") {
        auto& memory = append("temporal.memory-reconstruction");
        memory.parameters["age_period"] = U{6};
        memory.parameters["damage_rate"] = U{7};
        memory.parameters["decay_256"] = U{246};
        memory.parameters["failure_high"] = U{128};
        memory.parameters["recovery_low"] = U{16};
        memory.parameters["memory_dx"] = I{1};
        memory.parameters["memory_dy"] = I{-1};
        memory.parameters["cell_size"] = U{16};
    } else if (name == "refractory-orchard") {
        auto& field = append("temporal.excitable-fracture");
        field.parameters["seed_mode"] = S{"line"};
        field.parameters["seed_x_256"] = U{32};
        field.parameters["direction"] = S{"horizontal"};
        field.parameters["spread_pixels"] = U{4};
        field.parameters["active_ticks"] = U{6};
        field.parameters["refractory_ticks"] = U{18};
        field.parameters["address_step"] = I{10};
        field.parameters["xor_mask"] = U{16};
        field.parameters["recovery_256"] = U{64};
        auto& time = append("temporal.channel-time");
        time.parameters["g_delay"] = U{2};
        time.parameters["b_delay"] = U{5};
    } else if (name == "reconstruction-front") {
        auto& packet = append("fault.erasure-reconstruction");
        packet.parameters["tile_width"] = U{8};
        packet.parameters["tile_height"] = U{12};
        packet.parameters["loss_256"] = U{72};
        packet.parameters["reconstruction"] = S{"linear"};
        packet.parameters["retained_bits"] = U{15};
        auto& memory = append("temporal.memory-reconstruction");
        memory.parameters["initial_stress"] = U{80};
        memory.parameters["initial_variation"] = U{96};
        memory.parameters["damage_rate"] = U{5};
        memory.parameters["repair_rate"] = U{8};
        memory.parameters["repair_mix_256"] = U{80};
        memory.parameters["memory_dx"] = I{0};
        memory.parameters["memory_dy"] = I{1};
    } else if (name == "bitplane-tide") {
        auto& field = append("temporal.excitable-fracture");
        field.parameters["seed_mode"] = S{"luma"};
        field.parameters["seed_threshold"] = U{208};
        field.parameters["xor_mask"] = U{8};
        field.parameters["address_step"] = I{3};
        field.parameters["active_ticks"] = U{3};
        field.parameters["refractory_ticks"] = U{32};
        auto& bits = append("fault.bitplane-coupling");
        bits.parameters["plane_mask"] = U{31};
        bits.parameters["step_x"] = I{1};
        bits.parameters["step_y"] = I{1};
        bits.parameters["spacing"] = S{"dyadic"};
        bits.parameters["rule"] = S{"majority"};
    } else if (name == "raster-relapse") {
        auto& raster = append("temporal.raster-sync");
        raster.parameters["period_frames"] = U{48};
        raster.parameters["hsync_pixels"] = U{6};
        raster.parameters["line_pitch_delta"] = I{0};
        raster.parameters["roll_pixels"] = I{0};
        raster.parameters["field_offset"] = I{3};
        raster.parameters["field_mode"] = S{"weave"};
        auto& memory = append("temporal.memory-reconstruction");
        memory.parameters["trigger_threshold"] = U{20};
        memory.parameters["damage_rate"] = U{4};
        memory.parameters["memory_dx"] = I{-2};
        memory.parameters["memory_dy"] = I{0};
        memory.parameters["bit_mask"] = U{248};
        memory.parameters["repair_mix_256"] = U{128};
    } else {
        return std::nullopt;
    }
    return genome;
}

}  // namespace faultmine::core
