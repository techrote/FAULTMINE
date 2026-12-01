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

struct GeneratedSourceOrigin {
    std::string identity;
    std::string bitmap_bytes;
};

// Only the validating loader can construct this immutable, movable snapshot.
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
};

// An absent source-provenance.json is valid and returns nullopt. A present
// ledger must regenerate every origin, replay every direct origin transform,
// and account for the complete normalized bank. Malformed input throws.
[[nodiscard]] std::optional<GeneratedSourceProvenance> load_generated_source_provenance(
    const std::filesystem::path& directory, std::span<const core::ImageBuffer> bank);

// WriteMode has the research_io contract: create refuses an existing ledger;
// resume accepts only identical existing bytes; verify performs no writes.
// Existing mismatches are preflighted before publishing any missing files.
void save_generated_source_provenance(
    const std::filesystem::path& directory, const GeneratedSourceProvenance& provenance,
    WriteMode mode);

}  // namespace faultmine::research
