#include "faultmine/temporal_corruption_curation.hpp"

#include <array>
#include <stdexcept>
#include <string>
#include <utility>

namespace faultmine::core {
namespace {
using U = std::uint64_t;
using I = std::int64_t;
using S = std::string;
using FourU = std::array<U, 4U>;
using FourI = std::array<I, 4U>;
struct Edit {
    OperatorInstance& op;
    unsigned phase;
    void set(const char* name, ParameterValue value) {
        const auto found = op.parameters.find(name);
        if (found == op.parameters.end())
            throw std::invalid_argument("curated study requires existing parameter: " + S{name});
        if (parameter_kind(found->second) != parameter_kind(value))
            throw std::invalid_argument("curated study parameter kind differs: " + S{name});
        found->second = std::move(value);
    }
    void u(const char* name, const FourU values) { set(name, values[phase]); }
    void i(const char* name, const FourI values) { set(name, values[phase]); }
};
void broad_front(Edit& edit) {
    edit.set("seed_mode", S{"line"});
    edit.set("seed_x_256", U{32}); edit.set("seed_y_256", U{128}); edit.set("seed_radius", U{9});
    edit.set("direction", S{"right"}); edit.set("spread_pixels", U{3});
    edit.set("activation_threshold", U{64}); edit.set("coupling", U{96}); edit.set("charge_decay", U{16});
    edit.set("active_ticks", U{8}); edit.set("refractory_ticks", U{20});
    edit.u("clock_frames", {2U,1U,1U,1U});
    edit.i("address_step", {0,7,19,0}); edit.u("xor_mask", {0U,0U,0U,0U});
    edit.u("recovery_256", {256U,24U,24U,256U}); edit.set("trigger_threshold", U{0});
    edit.set("boundary", S{"fill"});
}
void local_memory(Edit& edit, const U ellipse, const bool contour) {
    edit.set("mask_mode", S{"ellipse"}); edit.set("mask_threshold", ellipse);
    edit.set("mask_invert", false);
    edit.set("clock_frames", U{1}); edit.set("cell_size", U{32});
    edit.set("initial_stress", U{0}); edit.set("initial_variation", U{24});
    edit.set("neighbor_coupling", U{64}); edit.set("trigger_threshold", U{0});
    edit.set("age_period", contour ? U{24} : U{16});
    edit.u("decay_256", {256U,254U,250U,256U});
    edit.u("damage_rate", contour ? FourU{0U,3U,5U,1U} : FourU{0U,2U,5U,1U});
    edit.u("repair_rate", {16U,16U,24U,64U});
    edit.u("repair_mix_256", {256U,160U,192U,256U});
    edit.set("failure_high", contour ? U{112} : U{96});
    edit.set("recovery_low", U{16}); edit.set("bit_mask", U{255});
    edit.i("memory_dx", contour ? FourI{0,0,0,0} : FourI{0,0,1,0});
    edit.i("memory_dy", contour ? FourI{0,1,2,0} : FourI{0,1,1,0});
    if (edit.phase == 3U) {
        // Every nonrepairing selected cell reaches the repair latch, while an
        // already repairing cell also reconstructs directly from current input.
        // Explicit parameters author visible recovery without clearing history.
        edit.set("failure_high", U{1}); edit.set("recovery_low", U{0});
        edit.set("neighbor_coupling", U{0}); edit.set("repair_rate", U{1});
    }
}
} // namespace

Genome refine_temporal_corruption_study(Genome genome, const U ordinal, const unsigned phase) {
    if (phase >= 4U) throw std::invalid_argument("curated temporal phase must be in 0..3");
    for (auto& op : genome.operators) {
        Edit edit{op, phase};
        if ((ordinal == 3U || ordinal == 18U) && op.type_id == "temporal.excitable-fracture") {
            broad_front(edit);
        } else if ((ordinal == 3U || ordinal == 18U) && op.type_id == "temporal.channel-time") {
            edit.set("g_delay", U{1}); edit.set("b_delay", U{2});
        } else if ((ordinal == 9U || ordinal == 14U) && op.type_id == "fault.bitplane-coupling") {
            // Dyadic 32*3 by 32*1 sampled exact woven cells at 384x256. These
            // significance-dependent linear offsets break that commensurability.
            edit.set("spacing", S{"linear"}); edit.set("rule", S{"majority"});
            edit.set("channel_shift", U{1}); edit.set("plane_shift", U{0});
            edit.u("plane_mask", {0U,96U,224U,0U});
            edit.i("step_x", {0,2,5,0}); edit.i("step_y", {0,1,3,0});
            edit.set("boundary", S{"clamp"});
        } else if ((ordinal == 9U || ordinal == 14U) && op.type_id == "temporal.excitable-fracture") {
            edit.set("seed_mode", S{"point"}); edit.set("seed_x_256", U{128}); edit.set("seed_y_256", U{128});
            edit.set("seed_radius", U{6}); edit.set("spread_pixels", U{3}); edit.set("direction", S{"all"});
            edit.set("active_ticks", U{6}); edit.set("refractory_ticks", U{24});
            edit.i("address_step", {0,3,9,0}); edit.u("xor_mask", {0U,0U,0U,0U});
            edit.u("recovery_256", {256U,32U,32U,256U}); edit.set("trigger_threshold", U{0});
        } else if ((ordinal == 7U || ordinal == 19U) && op.type_id == "fault.erasure-reconstruction") {
            edit.set("tile_width", U{16}); edit.set("tile_height", ordinal == 19U ? U{24} : U{16});
            edit.u("loss_256", ordinal == 19U ? FourU{0U,40U,88U,0U} : FourU{0U,40U,96U,0U});
            edit.set("field_phase", U{0}); edit.set("retained_bits", U{0});
            edit.set("search_radius", U{4}); edit.set("gate", S{"all"});
            edit.set("axes", ordinal == 19U ? S{"vertical"} : S{"cross"});
            edit.set("reconstruction", ordinal == 19U ? S{"nearest"} : S{"linear"});
            edit.set("mask_mode", S{"ellipse"}); edit.set("mask_threshold", ordinal == 19U ? U{144} : U{128});
            edit.set("mask_invert", false);
        } else if ((ordinal == 7U || ordinal == 19U) && op.type_id == "temporal.memory-reconstruction") {
            local_memory(edit, ordinal == 19U ? U{144} : U{128}, ordinal == 19U);
        } else if (ordinal == 15U && op.type_id == "temporal.raster-sync") {
            edit.u("hsync_pixels", {0U,3U,9U,0U}); edit.i("line_pitch_delta", {0,0,0,0});
            edit.i("roll_pixels", {0,0,0,0}); edit.i("field_offset", {0,1,3,0});
        } else if (ordinal == 15U && op.type_id == "temporal.memory-reconstruction") {
            local_memory(edit, U{160}, true);
            edit.set("age_period", U{32}); edit.u("decay_256", {256U,255U,253U,256U});
            edit.i("memory_dx", {0,0,0,0}); edit.i("memory_dy", {0,0,0,0});
            edit.set("bit_mask", U{248});
        } else if (ordinal == 16U && op.type_id == "fault.address-fracture") {
            edit.set("page_log2", U{5}); edit.set("levels", U{3});
            edit.set("axes", S{"alternating"}); edit.set("routing", S{"carry-positive"});
            edit.set("gate", S{"all"}); edit.set("field_phase", U{0});
            edit.u("fracture_256", {0U,112U,192U,0U});
            edit.set("mask_mode", S{"left"}); edit.set("mask_threshold", U{159}); edit.set("mask_invert", false);
        } else if (ordinal == 16U && op.type_id == "temporal.excitable-fracture") {
            edit.set("seed_mode", S{"point"}); edit.set("seed_x_256", U{96}); edit.set("seed_y_256", U{128});
            edit.set("seed_radius", U{6}); edit.set("spread_pixels", U{2}); edit.set("active_ticks", U{6});
            edit.i("address_step", {0,4,10,0}); edit.u("xor_mask", {0U,0U,0U,0U});
            edit.u("recovery_256", {256U,64U,32U,256U});
            edit.set("mask_mode", S{"left"}); edit.set("mask_threshold", U{159}); edit.set("mask_invert", false);
        }
    }
    return genome;
}
std::string_view refined_temporal_source_family(const U ordinal, const std::string_view original) noexcept {
    if (ordinal == 7U || ordinal == 14U || ordinal == 18U) return "spectral-ramp";
    return original;
}
std::string_view refined_temporal_study_name(const U ordinal, const std::string_view original) noexcept {
    if (ordinal == 7U) return "ramp-reconstruction";
    if (ordinal == 14U) return "spectral-bitplane-morph";
    if (ordinal == 18U) return "spectral-front-excavation";
    return original;
}
} // namespace faultmine::core

