# Generated-source provenance bundles

Status: additive Renaissance research, provenance ledger version 1. Draft/HOLD.
This is an archival and validation contract for generated source recipes. It
does not change the accepted source identity, genome, project, score or CPU
rendering contracts.

## Purpose and API

The source laboratory records both an internally generated original and the
explicit crop, scale, tile, mirror or channel operations that made a normalized
source. A score binds the exact normalized pixels it samples. This optional
ledger carries the earlier creation history through score exports, resume and
verification without making a pathname or external decoder part of rendering.

`include/faultmine/source_provenance.hpp` exposes:

```cpp
std::optional<GeneratedSourceProvenance> load_generated_source_provenance(
    const std::filesystem::path& directory,
    std::span<const core::ImageBuffer> bank);

void save_generated_source_provenance(
    const std::filesystem::path& directory,
    const GeneratedSourceProvenance& provenance,
    WriteMode mode);
```

An absent `source-provenance.json` returns `nullopt`; ordinary normalized-image
inputs do not require an invented generator history. A present ledger is
mandatory to validate: malformed metadata, missing originals, changed pixels,
unsupported versions or incomplete bank coverage throw contextual errors.
A dangling ledger symlink is an error, not absent provenance.

For generated campaign sources, `validate_generated_source_recipe(text,
source)` exposes the same strict generator parser and exact CPU replay without
requiring a score ledger. The caller supplies an already normalized image and
retains the exact recipe bytes in its own versioned receipt. Recipe text is
limited to 16 KiB. Source dimensions outside 1..4096, noncanonical source
storage and recipe/source dimension mismatches fail before generation. All
five generator patterns, strict fields/versions/Unicode and every RGBA byte
are checked; this helper does not infer a recipe for imported image inputs.

The loader returns an immutable, movable snapshot. Only the validating loader
can construct it. `ledger_bytes()` exposes the original JSON bytes,
`origins()` exposes the unique original identities and their exact BMP bytes,
`bank_identities()` exposes the sorted unique normalized identity set checked
by the loader, and `encoded_bytes()` reports the complete ledger-plus-origin file byte count
for export admission. Saving uses these validated bytes, so a later change to
an input filename cannot change an already admitted export. It does not retain
the borrowed source bank or a second copy of each transformed image.

The intended integration is to load the score and its normalized bank, validate
this optional ledger against that bank, include its `encoded_bytes()` in the
output budget, require exact equality between `bank_identities()` and the
score's validated source identity set, and save it alongside the copied score
and sources. This prevents attaching an otherwise valid snapshot from a
different source bank without reopening mutable input files. Score source
order and repeated sampling remain score semantics; this membership binding
does not reinterpret them. `verify`
uses the same validated snapshot and compares every existing provenance byte.
The caller is responsible for handling absence consistently: an unrelated
pre-existing output ledger must never be silently presented as the provenance
of an input that did not supply it.

## Exact format and meaning

The root object has exactly `source_provenance_version: 1` and an `origins`
array. Each origin object has exactly:

| Field | Required meaning |
| --- | --- |
| `identity` | Lowercase 64-digit normalized RGBA8 source identity |
| `recipe` | Complete source laboratory generator recipe |
| `transforms` | Ordered array of direct transforms of this original |

The generator recipe has exactly `source_lab_version`, `pattern`, `width`,
`height` and `seed`. Version is 1. The pattern is one of the existing five
source laboratory patterns, dimensions are 1..4096, and the seed uses the
existing 16-hex-digit `RootSeed` representation. Uppercase hexadecimal seed
digits retain the accepted seed parser's meaning. Generator names and source
identities remain case sensitive.

Each transform has exactly `source_transform_version`, `original_identity`,
`transformed_identity`, `crop_x`, `crop_y`, `crop_width`, `crop_height`,
`output_width`, `output_height`, `tiles_x`, `tiles_y`, `mirror_alternate` and
`channels`. Version is 1. `original_identity` must be the enclosing origin's
identity. Version 1 describes direct original-to-source transformations; it
does not imply an arbitrary graph or a chain through earlier transform entries.

Crop origin and extent must be contained in the generated original. A zero
crop extent means the remaining original extent, as in the established source
laboratory. Output dimensions are 1..4096, tile counts 1..64, mirror is a JSON
boolean, and channels are `rgba`, `r`, `g`, `b` or `luminance`. The existing
integer nearest-neighbour and channel rules are replayed without modification.

An original is materialized as `origins/<identity>.bmp`. The reader accepts only
the exact research BITMAPV4 encoding: a 122-byte file/header prefix, 32-bit
bottom-up BGRA pixels, explicit straight-alpha channel masks and the declared
sRGB header. Decoding followed by re-encoding must reproduce the entire input
byte sequence. Normalized identity remains the existing domain-separated
RGBA8 hash, independent of BMP storage order.

Original records may repeat an identity, including a demonstration whose two
chapters intentionally use the same generator and seed. Each recipe and each
transform is still validated and retained in the exact original ledger order.
The identical original BMP is stored once. Repeated normalized bank entries
are covered by their shared identity, after checking equal identities have
equal dimensions and pixels. This permits source reuse without fabricating
extra originals or dropping any recorded creation history.

## Strict parsing and replay

The existing strict JSON reader rejects duplicate keys, including duplicate
names expressed with Unicode escapes, malformed UTF-8, lone UTF-16 surrogate
escapes, invalid syntax and trailing JSON. Schema-owned objects reject unknown
and missing fields. Integer fields require unsigned decimal integer tokens;
booleans, negative zero, fractional values, exponent notation and overflow do
not silently coerce to integers. Legitimate JSON whitespace, object key order
and recognized Unicode escapes remain accepted and are preserved byte for
byte. The ledger has no new canonical hash or whitespace normalization rule.

Validation performs the following work before returning a snapshot:

1. Parse the complete strict ledger and check every declared resource bound.
2. Validate and identify the complete supplied normalized image bank.
3. Require each recorded transform target in that bank, with the declared
   output dimensions, and require coverage of every bank identity.
4. Validate the closed `origins` namespace and its digest-derived BMP names.
5. Decode each original, require its declared dimensions and normalized
   identity, and regenerate it from its exact source laboratory recipe.
6. Replay every transform directly from that original and require both its
   declared target identity and byte-for-byte equality with the bank image.

An original sampled directly by the bank needs no artificial identity
transform. A record with no transforms must itself occur in the bank. An
unrelated original cannot stand in for missing transformed-source provenance.
Equality checks include alpha and RGB beneath zero alpha; a plausible recipe
or filename alone is insufficient evidence.

The directory, ledger, origins directory and origin files reject direct
symbolic links. Origin filenames are derived exclusively from validated
lowercase digests. The origins namespace rejects unlisted files, directories
and incomplete writer reservations. Other score/export files outside that
namespace remain the responsibility of their existing bundle format.

## Bounded resources

| Resource | Bound |
| --- | --- |
| Ledger bytes | 1 MiB before JSON parsing |
| Origin records | 1..64 |
| Transform records | At most 256 over all originals |
| Original generation work | Sum of declared RGBA byte counts, including repeated records, at most 128 MiB |
| Transform replay work | Sum of declared output RGBA byte counts, including repeated transforms, at most 512 MiB |
| Retained original payload | At most 128 MiB plus at most 64 BMP headers |
| Normalized input bank | 1..64 entries, each at most 64 MiB, at most 256 MiB total |
| Individual generator/transform dimensions | 1..4096 in each axis |

All metadata bounds and target-bank membership checks precede original
generation and transform allocation. The original read ceiling is the
declared recipe pixel count plus 122 bytes, not a generic unrestricted file
size. The loader decodes and processes one origin and one transformed output
at a time. Each generated comparison image is released before its transforms
run. Temporary BMP re-encoding, normalized hashing, JSON object overhead and
allocator bookkeeping are additional bounded costs; these payload budgets
are not a claim that process RSS equals a single table entry.

## Publication, resume and verification

The saver first checks all existing ledger/origin paths and bytes. A known
mismatch therefore fails before it publishes any missing origin. `create`
refuses an existing ledger even when identical, while allowing identical
content-addressed origin files left by an interrupted pre-ledger write.
`resume` permits only byte-identical existing artifacts and fills missing
ones. `verify` creates neither files nor directories.

Origins are written first through the existing complete-file, no-overwrite
research writer. The ledger is written last as the publication marker. A
failure may leave complete origin files without a ledger; the next explicit
create/resume operation can validate and reuse those files. Incomplete `.part`
writer reservations are never silently removed. This is per-file atomic
publication, not a new multi-file transactional filesystem.

The exact loaded JSON bytes and exact canonical original BMP bytes are copied.
Changing only whitespace in an already exported ledger is consequently a
resume/verify mismatch, even when the decoded recipes have the same meaning.
This preserves the supplied record, rather than quietly rewriting history.

## Qualification

`tests/source_provenance_tests.cpp` covers two actual generated originals,
crop/tile/mirror/channel transforms, direct original sampling, complete bank
coverage, repeated genuine records, immutable snapshot export, exact Unicode
path roundtrips, missing files, modified pixels and alpha, noncanonical BMP
headers, strict JSON/Unicode/type/version failures, declared work limits before
large allocations, preflight-before-publication, create/resume/verify and
symlink rejection where unprivileged symlink creation is available.

The native Windows WIC alpha qualification remains the independent test in
`tests/test_renaissance_foundry.py`. This source provenance reader uses the
exact research BMP adapter rather than a decoder-dependent normalization path.
Windows CI still qualifies compiler, filesystem and wide-path behavior; no
physical owner visual acceptance is implied.
