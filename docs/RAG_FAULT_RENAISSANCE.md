# FAULT-RENAISSANCE-001 contract

Status: research candidate, **Draft/HOLD pending owner visual evaluation**. No automatic merge. Accepted base: `acb46e8c6f0c112dba41185b1e386c9f0e7d7db0`.

## Compatibility

The v1 engine, genome, project, entropy, source identity, operator meanings and existing golden fixtures remain unchanged. New operators use distinct type IDs and explicit type version 1. `minimum_topology_mutation_policy` is nonserialized descriptor metadata: new operators require topology policy 2, so existing mutation policy 1 insertion/substitution draws retain the exact accepted catalogue order and size. Existing genes of the new operators can still be mutated by their typed descriptors. The new directional excavation policy preserves topology. Adding new types must not silently reinterpret a saved v1 search address.

The CPU is authoritative. The optional cloud build invokes the same C++ core, without WIC or D3D11; it does not constitute a supported Linux desktop port or physical Windows acceptance. No GPU rendering alternative is introduced.

## Generated source laboratory v1

Five internal integer patterns: `relay-garden`, `test-chart`, `contour-field`, `glyph-grid`, `noise`. Inputs are the pattern, explicit width/height and 64-bit seed. Dimensions are 1..4096. Drafting uses the fixed 1024×768 integer plane; noise/glyph entropy uses the accepted mix64 primitive. Source provenance includes the complete versioned generator recipe and the usual normalized RGBA8 source identity. The original pixels are materialized with the review output; no external service or decoder is required to regenerate them.

Source transforms crop a contained rectangle (zero crop extent means remaining source extent), use exact floor nearest-neighbour scale/tiling, optionally mirror alternate tiles, and extract RGBA, R, G, B or accepted integer luminance. Tile counts are 1..64. Alpha is retained. Transforms produce new normalized identities and a recipe binding original and transformed identities; the original identity is never reassigned to changed pixels.

## Cloud qualification

```
cmake -S . -B build-core -G Ninja -DFAULTMINE_CORE_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-core --parallel 4
ctest --test-dir build-core --output-on-failure
```

Windows defaults, MSVC `/W4 /WX`, static runtime, WIC normalization, D3D11 presentation and native tests remain the shipping gate. Core-only mode uses `-Wall -Wextra -Wpedantic -Werror` on GCC. Exact-source native evidence and owner visual approval are reported independently.
