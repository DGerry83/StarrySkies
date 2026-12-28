# AE/G9 Investigation

## Date: 2026-12-28
## Status: Blocked on AE Ghidra tab and remote credential environment
## Type: PlanImplementation

### Current findings

- The AV DLL already advertises only OG 1.10.163 and AE 1.11.240 and passes Query/Load/Version metadata inspection. No AE feature is considered verified from that evidence.
- The OG-only runtime gate deliberately rejects AE until native mappings are established.
- Required AE surface is inventoried in `AE_SITE_LEDGER.md`: type-5 entry/continuation and vtable, renderer shadow-state/global layout, pass/property/geometry layouts, render-target layouts and logical IDs, and Smooth-bloom targets.
- NV-Remote workflow is reviewed: package an install-root ZIP, transfer through `C:\AgentStaging`, back up the remote install, extract remotely, verify hashes, and pull logs/captures. Local commands use `pwsh -File`; remote script blocks target PowerShell 5.1 and credentials come from `NVREMOTE_AGENT_PW`.

### Blockers

- Stop for the required Ghidra context switch: AE 1.11.240 must be the active Ghidra program before any AE native analysis. `get_program_info` is required before other Ghidra operations.
- `NVREMOTE_AGENT_PW` is not currently set in the local environment. Remote inventory/deployment requires it or an interactive credential prompt.
