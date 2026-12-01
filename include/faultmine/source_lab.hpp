#pragma once
#include "faultmine/determinism.hpp"
#include "faultmine/image.hpp"
#include <string>
#include <string_view>
#include <vector>
namespace faultmine::core {
inline constexpr std::uint32_t kSourceLabVersion=1;
struct GeneratedSourceSpec {
    std::string pattern{"relay-garden"};
    std::uint32_t width{384}, height{256};
    RootSeed seed{0x72656e6169737361ULL};
};
struct SourceTransformSpec {
    std::uint32_t crop_x{},crop_y{},crop_width{},crop_height{};
    std::uint32_t output_width{384},output_height{256},tiles_x{1},tiles_y{1};
    bool mirror_alternate{false};
    std::string channels{"rgba"};
};
[[nodiscard]] std::vector<std::string_view> generated_source_patterns();
[[nodiscard]] ImageCreateResult generate_source(const GeneratedSourceSpec& spec);
[[nodiscard]] std::string serialize_generated_source_spec(const GeneratedSourceSpec& spec);
[[nodiscard]] ImageCreateResult transform_source(const ImageBuffer& source,const SourceTransformSpec& spec);
[[nodiscard]] std::string serialize_source_transform(std::string_view original_identity,std::string_view transformed_identity,const SourceTransformSpec& spec);
}
