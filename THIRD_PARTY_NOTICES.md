# Third-Party Notices

Starry Skies is GPL-3.0. This file records dependency provenance and the location of upstream notices. Runtime prerequisites such as F4SE and Address Library are separate and are not redistributed.

## CommonLibF4 AV

- Repository: https://github.com/LucaDotGit/CommonLibF4
- Pin: `e337150ac993daaa9d089fcddf7a6ce9a6bad42f`
- License: MIT, copyright 2019 ryan-rsm-mckenzie
- Notice: `licenses/CommonLibF4-AV-MIT.txt`

## TheStars

- Repository: https://github.com/DGerry83/TheStars
- Integration pin: `1993eafb5f930ba3b36c513d7a7cae8932992e40`
- License: MIT, copyright 2026 DGerry83 and TheStars contributors
- Notice: `licenses/TheStars-MIT.txt`
- Data notices: `DATA_LICENSE.txt`

## Dear Modding UI API

- Repository: https://github.com/Dear-Modding-FO4/DearModdingUI-API
- Pin: `acabd633c9d3b9c774247c635b6fe2a22f9807ea`, ABI 2.2
- License: GPL-3.0
- Notice: `licenses/DearModdingUI-API-GPL-3.0.txt`
- The host is optional and is not linked or redistributed. Minimum supported host version for the Starry Skies UI is Dear Modding UI 0.2.5.

## fmt and spdlog

- Sources: vcpkg dependencies used by CommonLibF4 AV
- Licenses: see `licenses/fmt-copyright.txt` and `licenses/spdlog-copyright.txt`
- Exact package versions are resolved by the root `vcpkg.json` builtin baseline.

## nlohmann/json

- Repository: https://github.com/nlohmann/json
- Version used by TheStars: 3.12.0, commit `55f93686c01528224f448c19128836e7df245f72`
- License: MIT
- Notice: `licenses/nlohmann-json-MIT.txt`

## Catalog Data

The release bundles HYG-only RealSky and expanded HYG + Tycho-2 250k/400k catalogs. HYG and Tycho-2 data have separate attribution, share-alike, and noncommercial terms. See `DATA_LICENSE.txt` and the preserved upstream notices in `assets/data/`.
