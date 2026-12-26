# Starry Skies — Locked Core Type Contracts

All Core types use `namespace StarrySkies` and no Application or Infrastructure dependencies.

## ValidationResult

Header: `src/Core/Catalog/ValidationResult.h`.

- `ValidationError`: `std::string Field`, `std::string Message`, `std::optional<std::size_t> StarIndex`.
- `ValidationResult`: `std::vector<ValidationError> Errors`, `std::size_t RejectedCount{0}`, `std::size_t AcceptedCount{0}`.
- `IsValid()` returns `Errors.empty()`.
- `HasErrors()` returns `!Errors.empty()`.
- `ErrorCount()` returns `Errors.size()`.
- Valid-result construction has no error-list heap allocation. Error results may allocate strings/vectors during settings/load validation, never in the render hot path.
- Include from other Core features as `../Catalog/ValidationResult.h` where relative to the including file.

## Math and catalog

`src/Core/Catalog/MathTypes.h`:

- `Vector3`: float `X,Y,Z`, finite check, dot product, Euclidean length, equality and basic vector arithmetic.
- `Color3`: float `R,G,B`, finite check, equality.
- `EulerDegrees`: float `X,Y,Z`, finite check, equality.
- `Mat4`: 16 row-major floats. `TransformPoint(Vector3, Mat4)` returns `ClipPosition`, using `clip = M * {direction,1}` where `clip.x = m[0]*X + m[1]*Y + m[2]*Z + m[3]`.
- `ClipPosition`: float `X,Y,Z,W`.

`CatalogOrigin`: `Hyg=0`, `Legacy=1`, `Procedural=2`, `Synthetic=3`. `IsProcedural()` is true only for `Procedural`.

`CatalogId`: unsigned 64-bit `High`, `Low`. `{0,0}` is valid as the pre-publication state; publication assigns a nonzero runtime ID later.

`SourceRecordId`: `CatalogOrigin Origin`, unsigned 64-bit `Value`. Value zero is allowed. Equality uses both fields.

`CatalogMetadata` fields:

- `DisplayName` (`std::string`, max 63 UTF-8 bytes, no embedded NUL)
- `Origin` (`CatalogOrigin`, values 0–3)
- `ReadOnly` (`bool`)
- `HasCustomName` (`bool`; non-empty name is not required)
- `HeroCount` (`std::uint32_t`; exact hero-flagged count)
- `GenerationSeed` (`std::int32_t`)
- `GenerationParams` (`std::array<float,8>`, all finite)
- `Rotation` (`EulerDegrees`, finite and each component 0–360)
- `CreatedUtc` (`std::string`, max 31 UTF-8 bytes, no embedded NUL)
- `SourceName`, `SourceVersion`, `DataLicense` (`std::string`; require valid UTF-8 and no embedded NUL)

`StarRecord` fields:

- `Id` (`SourceRecordId`)
- `Direction` (`Vector3`, finite and length within `1e-4` of 1)
- `ApparentMagnitude` (`float`, finite, unbounded)
- `Color` (`Color3`, finite and each channel >=0; HDR >1 is valid)
- `TemperatureK` (`float`, finite and >0)
- `DistancePc` (`float`, finite and >=0; zero means unknown)
- `Spectral` (`int`, 0–7 or 255)
- `Hero` (`bool`)

`Catalog` fields: `Id`, `Metadata`, `Stars` (ordered vector), `SourcePath` (`std::filesystem::path`). An empty catalog is valid when `HeroCount == 0`. `CatalogValidator::Validate(const Catalog&) -> ValidationResult` enforces all rules above plus origin-qualified ID uniqueness.

## Rotation

`Vector3 RotateCatalogDirection(const Vector3& direction, const EulerDegrees& rotation) noexcept`.

Apply active right-handed X, then Y, then Z using TheStars formulas (`Rz * Ry * Rx`). Do not normalize or `fmod` angles; metadata validation enforces the range. A 360-degree rotation is compared to identity with tolerance `1e-5`. FO4 sky transforms belong to C05/C16, not C03.

## Render settings

- `StarSizeMode`: `Angular=0`, `Legacy=1`.
- `BloomMode`: `Game=0`, `Custom=1`, `Off=2`.
- `CustomBloomPipeline`: `Classic=0`, `SoftHdr=1`.

`RenderSettings` fields/defaults:

- `Exposure = 3.0F`
- `SizeMode = StarSizeMode::Legacy`
- `AngularSigma = 1.0F`
- `LegacyPixelSigma = 0.5F`
- `BloomMode BloomMode = BloomMode::Game`
- `CustomBloomPipeline BloomPipeline = CustomBloomPipeline::SoftHdr`
- `BloomThreshold = 0.08F`
- `BloomIntensity = 0.5F`
- `Extinction = 0.0F`
- `Dimming = 0.0F`

Provide `IsFinite()` and default equality. `RenderSettingsValidator::Validate(const RenderSettings&) -> ValidationResult` checks all fields unconditionally: EV [-2,8], angular sigma [1,2], legacy sigma [0.5,4], threshold [0,0.1], intensity [0,2], extinction/dimming [0,2], and all enum memberships. `Reset(RenderSettings&) noexcept` assigns `RenderSettings{}`.

Bloom conversions are free functions in `RenderSettings.h` and remain unclamped: threshold UI = linear*100, from UI = display/100; intensity UI = sqrt(2*linear), from UI = display²*0.5. Validators own range rejection.

## Projection and motion

`CameraBasis`: `Vector3 Right`, `Up`, `Forward`, plus `VerticalFovRadians`.

`ProjectionTarget`: unsigned `Width`, `Height`.

`ProjectionResult`: `IsVisible`, `CenterX`, `CenterY`, `SigmaPixels`, `HalfExtentPixels`, `ViewZ`.

`ProjectStar(rotatedDirection, cameraBasis, target, sizeMode, angularSigma, legacyPixelSigma) -> ProjectionResult`:

- Use the TheStars pinhole basis formula. `viewZ <= 0.001` is invisible.
- Center X = `(ndcX*0.5+0.5)*width`; center Y = `(0.5-ndcY*0.5)*height`.
- Angular sigma = `angularSigma * (pi/10800) * height / (2*tan(fovY/2))`; legacy sigma = `legacyPixelSigma`.
- Clamp sigma to `[0.5,100]`; half extent = `3.5*sigma`.
- Cull outside `-halfExtent <= center <= size+halfExtent` on either axis.
- Invalid viewport/non-finite inputs are invisible; non-finite sigma falls back to 0.5 before clamping.

`ComputeMotionVector(currentClip, previousClip) -> MotionVectorResult`:

- Divide current and previous XY by their W values before subtraction.
- Return `(currentNdcX-previousNdcX)*(-0.5F)`, `(currentNdcY-previousNdcY)*(+0.5F)`, `Z=0`, `W=1` in `MotionVectorResult`.
- If either W is non-positive or any value is non-finite, return `IsValid=false` with zero vector.

## Generation recipe

`GenerationSettings` has `AlgorithmVersion=1`, `Seed=12345`, `Count=50000`, `HeroCount=128`, and 18 float fields with TheStars defaults: `MinMagnitude`, `MaxMagnitude`, `MainSequenceStrength`, `RedGiantFrequency`, `ColorSaturation`, `MagnitudeBias`, `PopulationBias`, `Clustering`, `DiscFlatness`, `DiscFalloff`, `BandBoost`, `BandSharpness`, `BulgeIntensity`, `BulgeWidth`, `BulgeHeight`, `BulgeSoftness`, `BulgeNoiseScale`, `BulgeNoiseStrength`.

`GenerationRecipe` has `SchemaVersion=1`, `AlgorithmVersion=1`, and nested `Settings`. Root and nested algorithm versions must both equal 1.

`RecipeValidator::Validate(const GenerationRecipe&) -> ValidationResult` uses TheStars API ranges (not UI ranges), float storage/bounds, `double(maxMagnitude) > double(minMagnitude) + 1.17`, integer `heroCount <= count/4`, and cross-field checks only when constituent fields are valid. Error fields are `recipe.schemaVersion`, `recipe.algorithmVersion`, and `generation.<name>`. C11 owns JSON structural validation.

## State transitions

`RendererState`: `Initializing`, `Active`, `VanillaFallback`, `UnsupportedRuntime`.

Legal non-self transitions:
- `Initializing -> Active`
- `Initializing -> VanillaFallback`
- `Initializing -> UnsupportedRuntime`
- `Active -> VanillaFallback`
- `Active -> UnsupportedRuntime`
- `VanillaFallback -> Initializing`

All other transitions are illegal. UnsupportedRuntime is terminal.

`CatalogState`: `Loading`, `Ready`, `Failed`.

Legal non-self transitions:
- `Loading -> Ready`
- `Loading -> Failed`
- `Ready -> Loading`
- `Failed -> Loading`

`RetainsPreviousReadyCatalog(state)` is true for `Loading` and `Failed`. `ShouldUseVanillaFallback(state, hasPreviousReady)` is true only for `Failed && !hasPreviousReady`.

`GenerationState`: `Idle`, `Generating`, `Cancelling`, `Saving`, `Error`.

Legal non-self transitions:
- `Idle -> Generating`
- `Generating -> Saving`
- `Generating -> Idle`
- `Generating -> Cancelling`
- `Generating -> Error`
- `Cancelling -> Idle`
- `Cancelling -> Generating`
- `Cancelling -> Error`
- `Saving -> Idle`
- `Saving -> Error`
- `Error -> Idle`
- `Error -> Generating`

`CanPublishResult(resultRequestId, activeRequestId, state)` is true only when the ID is nonzero, IDs match, and state is `Generating` or `Saving`.

All transition helpers are pure `constexpr`/`noexcept` functions with no payload dependencies or self-transitions.
