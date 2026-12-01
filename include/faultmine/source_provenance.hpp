#pragma once

#include "faultmine/image.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace faultmine::research {

enum class WriteMode;

inline constexpr std::size_t kMaximumSourceProvenanceJsonBytes = 1024U * 1024U;
inline constexpr std::size_t kMaximumSourceProvenanceOrigins = 64U;
inline constexpr std::size_t kMaximumSourceProvenanceTransforms = 256U;
inline constexpr std::size_t kMaximumSourceProvenanceOriginBytes = 128U * 1024U * 1024U;
inline constexpr std::size_t kMaximumSourceProvenanceTransformBytes = 512U * 1024U * 1024U;
inline constexpr std::size_t kMaximumGeneratedSourceRecipeBytes = 16U * 1024U;

// Strictly replay a standalone source-laboratory-v1 recipe against already
// normalized source pixels. Used by generated campaign source receipts.
// Unsupported fields/versions, excessive input and any pixel mismatch throw.
void validate_generated_source_recipe(std::string_view text, const core::ImageBuffer& source);

struct GeneratedSourceOrigin {
    std::string identity;
    std::string bitmap_bytes;
};

// Only the validating loader/factories construct this immutable, movable snapshot.
// Exact JSON and canonical BITMAPV4 bytes survive export; no source recipe is
// inferred from an image or rewritten under a different generator version.
class GeneratedSourceProvenance {
public:
    GeneratedSourceProvenance(GeneratedSourceProvenance&&) noexcept = default;
    GeneratedSourceProvenance& operator=(GeneratedSourceProvenance&&) noexcept = default;
    GeneratedSourceProvenance(const GeneratedSourceProvenance&) = delete;
    GeneratedSourceProvenance& operator=(const GeneratedSourceProvenance&) = delete;

    [[nodiscard]] std::string_view ledger_bytes() const noexcept { return ledger_; }
    [[nodiscard]] std::span<const GeneratedSourceOrigin> origins() const noexcept { return origins_; }
    // Sorted unique identities of the complete bank validated by the loader.
    // Exporters bind this set to their already validated score source bank.
    [[nodiscard]] std::span<const std::string> bank_identities() const noexcept { return bank_identities_; }
    [[nodiscard]] std::size_t encoded_bytes() const noexcept;

private:
    GeneratedSourceProvenance() = default;
    std::string ledger_;
    std::vector<GeneratedSourceOrigin> origins_;
    std::vector<std::string> bank_identities_;

    friend std::optional<GeneratedSourceProvenance> load_generated_source_provenance(
        const std::filesystem::path&, std::span<const core::ImageBuffer>);
    friend std::optional<GeneratedSourceProvenance> capture_generated_source_provenance(
        const std::filesystem::path&, const core::ImageBuffer&);
    friend std::optional<GeneratedSourceProvenance> combine_generated_source_provenance(
        std::span<const GeneratedSourceProvenance* const>, std::span<const core::ImageBuffer>);
};

// An absent source-provenance.json is valid and returns nullopt. A present
// ledger must regenerate every origin, replay every direct origin transform,
// and account for the complete normalized bank. Malformed input throws.
[[nodiscard]] std::optional<GeneratedSourceProvenance> load_generated_source_provenance(
    const std::filesystem::path& directory, std::span<const core::ImageBuffer> bank);

// Capture available genesis for one already-normalized image. Recognizes
// <image>.source.json, campaign source.bmp + source.recipe.json, and an adjacent
// ledger (or the parent ledger of a sources/ image). Available malformed claims
// fail; absent claims return nullopt. Selected original BMP bytes are retained.
[[nodiscard]] std::optional<GeneratedSourceProvenance> capture_generated_source_provenance(
    const std::filesystem::path& image_path, const core::ImageBuffer& source);

// Merge/filter up to 64 captured snapshots into a complete validated bank.
// Null pointers mean no available genesis. No original files are reopened.
// V2 ledgers explicitly list normalized_only identities for unclaimed members;
// no generated origin is inferred for an ordinary normalized source.
// With no supplied provenance this returns nullopt after validating the bank.
[[nodiscard]] std::optional<GeneratedSourceProvenance> combine_generated_source_provenance(
    std::span<const GeneratedSourceProvenance* const> snapshots,
    std::span<const core::ImageBuffer> bank);

// WriteMode has the research_io contract: create refuses an existing ledger;
// resume accepts only identical existing bytes; verify performs no writes.
// Existing mismatches are preflighted before publishing any missing files.
void save_generated_source_provenance(
    const std::filesystem::path& directory, const GeneratedSourceProvenance& provenance,
    WriteMode mode);

}  // namespace faultmine::research
