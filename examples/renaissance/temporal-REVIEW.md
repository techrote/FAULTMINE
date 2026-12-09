# Temporal research review

These are actual CPU outputs of the five new temporal operators on one original deterministic geometric test source. The contact sheet uses nearest-neighbour resizing solely for presentation. Five unscaled frame20 PNGs and their exact genomes are retained beside it. No image-generation model or external decoder corruption produced the outputs.

`temporal-gallery-receipts.json` binds normalized source, canonical genome, explicit frame, decoded RGBA8 output identity and PNG transport hash. The Linux x64 C++ core produced this evidence. Native Windows equivalence and physical owner visual acceptance remain separate gates.

## Start with motion and raster

**Motion lattice — PROMOTE recommendation.** On actual full-size frame20, the cyan rings remain identifiable while their nested contours curl, split and trail into the amber architecture. The lower registration bars turn into a slow turbulent memory field. It demonstrates recursive geometry and retained shape, with much more spatial character than simple translational feedback. Later frames darken under the explicit decay parameter; use mix/decay to balance persistence.

**Raster sync — PROMOTE recommendation.** The contact sheet shows systematic slanted tearing, woven fields and moving roll, with coherent alternating cyan/amber bands. Frame0 already simulates a pitch mismatch. The effect meaningfully breaks image structure instead of changing colour alone.

**Channel time — PROMOTE recommendation.** Separated red/green/blue temporal edges are crisp and the geometry remains readable. This is particularly useful after another motion source; a still upstream image correctly cannot invent channel history differences.

**Codec prediction — PROMOTE recommendation with restrained presets.** Full-size frame8 preserves the ring/architecture distinction while puncturing both with displaced blocks and wrong residual. By frame20 the image is much noisier. That progression and the frame24 keyframe reset are explicit, not playback glitches. Lower failure probability or residual error when preserving large forms matters. It is a synthetic codec-like model, not an assertion of any real codec's failure behaviour.

**History combine — CANDIDATE.** Five-tap bitplane history is technically useful but visually subtler on this source than the other four families. It adds serrated temporal contours without establishing an equally distinctive standalone visual identity. Retain in the laboratory and expose the exact modes; do not automatically admit it as a finished artwork. Min/max/median remain useful controlled experiments. No numeric novelty score decided these recommendations.

## Reproduce a retained image on Windows

From a source checkout with a Release build:

```powershell
.\build\Release\FAULTMINE-render.exe --verify --frame 20 `
  .\examples\renaissance\temporal-test-pattern.bmp `
  .\examples\renaissance\temporal-motion-lattice.genome.json `
  .\examples\renaissance\temporal-motion-lattice-frame-20.png
```

Substitute `channel-time`, `history-combine`, `codec-prediction` or `raster-sync` for the other exact replays. Verification must compare decoded canonical pixels, not PNG container bytes.

Every recipe includes a simple upstream progressive raster roll so its input changes over semantic time. The second operator is the named experiment. This is ordinary, explicit stack composition. The moving-image set is frames0..23; the contact samples0,4,8,12,16,20. Original source and all PNGs are opaque; their decoded RGBA8 alpha is255.

## Qualification recorded here

- All five recipes rendered24 streamed frames using the actual C++ CPU implementation.
- The renderer's normalized source and five retained output identities were independently recomputed from BMP/PNG pixels.
- Complete genotype/source/output provenance is retained.
- Dedicated C++ tests passed strict GCC warning checks, known-answer arithmetic, five frozen output hashes, negative limits and independent-versus-streamed replay.
- AddressSanitizer and UndefinedBehaviorSanitizer passed the operator contracts; LeakSanitizer could not run under the host's ptrace environment, so leak checking is not claimed.
- The five-row contact sheet plus full-size motion frame20 and codec frame8 were opened and visually inspected.
- This is a technical/curatorial review recommendation. The owner retains the final ADMIT / REVISE / REJECT decision.

## Measured performance and recovery boundary

The retained `temporal-performance.json` contains Linux GCC Release measurements on this hosted session, with three samples per frame8 workload. Each workload includes a simple progressive raster roll followed by the named operator. At384×256, median9-tick requests ranged43.54–134.77ms; at1920×1080,952.20–4319.80ms. These are replay latency measurements, not playback FPS or owner-hardware promises. The32-frame384×256 three-operator sequence took216.218ms through one streamed replay versus3702.49ms through independent frame requests; all32 output identities agreed exactly. The retained benchmark source reproduces the measurement definitions.

A later attempt to optimize the raster/history inner loops was interrupted by cloud disk/memory exhaustion and executor restart. Those unqualified loop changes were removed. The verified streamed sequence implementation remains; its retained measurements describe the restored operator implementation. The empty interrupted measurement was discarded. Temporary build products were lost during restart, while authored source, gallery files and receipts survived. Native CI must requalify the recovered integration before acceptance.
