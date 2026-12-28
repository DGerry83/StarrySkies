# Planning Worksheet: Shared Absolute Sky Alignment
## Date: 2026-12-28
## Type: Bugfix
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Step 1 — Core Entities and State

| Entity | Identity | Attributes | Relationships | Lifetime |
|--------|----------|------------|---------------|----------|
| Game date/time | Current `RE::Calendar` state | Game year, one-based month/day, fractional hour | Read by Composition and converted to elapsed days | Transient |
| Elapsed game days | One double value for a frame | Gregorian days from 2287-10-23 midnight plus hour/24 | Input to current/previous sidereal transforms | Transient |
| Catalog metadata | Built-in catalog path | Euler X/Y/Z rotation, display name, protection, provenance | Loaded with star records and consumed by catalog-direction rotation | Persistent |
| Built-in catalog bytes | `RealSky.bin`, staged 250k/400k files | STRC header and star records | Only the 12-byte v5 Euler field changes; all other bytes remain identical | Persistent |
| Alignment reference | Capture timestamp and HIP ID | Catalog/rotated/sky directions and Stellarium ENU direction | Independent before/after validation evidence | Persistent evidence |

### Step 2 — Behaviors and Responsibilities

| Component | Single-Sentence Responsibility | Command / Query / Both |
|-----------|--------------------------------|------------------------|
| `ComputeGameDaysFromCalendar` | Converts a Gregorian game date and hour into elapsed days from the game epoch | Query |
| `ComputeSiderealSkyRotation` | Computes the sidereal matrix for elapsed days | Query |
| `RotateCatalogDirection` | Applies stored Euler metadata to a catalog direction | Query |
| `StrcCatalogRepository` | Loads and saves STRC catalogs without changing their meaning | Both |
| Session catalog realignment utility | Updates only the validated built-in Euler fields and proves all other bytes are preserved | Command |
| Alignment simulation | Measures corrected directions against independent Stellarium references | Query |

### Step 3 — Data Flow

```text
RE::Calendar year/month/day/hour
  --(calendar fields)--> Composition
  --(double elapsed Gregorian days)--> ComputeSiderealSkyRotation
  --(current/previous engine rows)--> EngineFrame
  --(frame transforms)--> Star renderer

Built-in STRC file
  --(unchanged star records + corrected Euler metadata)--> StrcCatalogRepository
  --(Catalog)--> RotateCatalogDirection
  --(rotated directions)--> Engine-frame sky transform
  --(world directions)--> Star renderer

Preserved captures + exact-time Stellarium CSV
  --(HIP directions)--> Independent alignment simulation
  --(RMS/max/angular motion)--> Acceptance evidence
```

Direct calls are sufficient; no event bus or new persistent state is needed.

### Step 4 — Boundaries and Interfaces

| Interface | Defined In | Implemented By | Consumed By | Purpose |
|-----------|------------|----------------|-------------|---------|
| `ComputeGameDaysFromCalendar(int, unsigned, unsigned, double)` | `src/Core/Rendering/SiderealSky.h` | `SiderealSky.cpp` | `src/Composition.cpp`, Core tests | Converts calendar fields without exposing engine types to Core |
| `ICatalogRepository` | Application catalog abstraction | `StrcCatalogRepository` | Catalog use cases | Loads corrected built-in metadata through the existing path |
| `IFileSystem` / `IAtomicFileWriter` | Infrastructure persistence abstractions | Windows implementations | STRC repository and session validation | Preserves existing file safety and user-catalog boundaries |
| Alignment JSON/CSV evidence | Session artifacts | Existing capture button and Stellarium export | Analysis script | Verifies results independently of production code internals |

### Layering Check

- [x] Core imports nothing from Application or Infrastructure.
- [x] Application imports from Core only; no Application change is required.
- [x] Infrastructure imports from Core and Application; no production Infrastructure change is required.
- [x] Public function signatures and persisted schemas remain unchanged.
