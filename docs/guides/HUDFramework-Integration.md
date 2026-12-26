# HUDFramework Widget Integration

Everything needed to build or maintain HUDFramework HUD meter widgets for Fallout 4.
The crosshair-tint inheritance fix and the widget-owned-positioning pattern have their
own doc: **`docs/guides/HUD-Widget-Tinting.md`**.

## Toolchain (SWF authoring)

- **Compile widgets with Flex SDK 4.6** (`TOOLS\FlexSDK46\bin\mxmlc
  -target-player=11.1 -static-link-runtime-shared-libraries=true`) — emits genuine
  ABC 46.16, CWS v14, FFDec-clean.
  - **GFx rejects AIR SDK 51's output**: default ZWS/LZMA compression (GFx accepts FWS/
    CWS only), and its DoABC blocks are ABC 47.16 whose *body* uses post-46 encoding —
    byte-patching the version stamp does NOT work (GFx rejects silently, FFDec reports
    "premature end of stream"). Vanilla HUDMenu/HUDFramework/KillCount/MHK are all
    ABC 46.16.
- Verify any built SWF parses in FFDec (`TOOLS\JPEXS\ffdec-cli.exe -export script ...`);
  a `SEVERE: Error during tag reading ... DoABC2` line means GFx won't load it either.
- SWF version cap ≤15–17 (vanilla HUDMenu is v15).
- AS3-only widgets work fine — no Adobe Animate/.fla needed. Draw with `graphics.*`
  (no filters/blends/fonts).

## Widget recipe (working)

Document class extends `MovieClip` implementing the dev-kit `hudframework.IHUDWidget`
(`processMessage(command:String, params:Array)` — int commands arrive as **strings**).
Bottom-up fill = bright layer clipped by a bottom-anchored mask MovieClip. Widget SWFs
load into the **same** ApplicationDomain (the bundled `hudframework.IHUDWidget` copy is
required and works); shared support classes that are identical across SWFs are benign
(first-loaded definition wins).

## HUDFramework internals that matter (1.0f, decompiled)

- `HUD_WidgetLoaded` fires via `CallFunctionNoWait` at load-**request** time — a load
  message lost while the HUD is closed looks like success in the log. Same for
  `HUD_WidgetUnloaded` at unload-request time.
- **`UnregisterWidget` never unloads the SWF** (decompiled `HUDFramework.psc`) — it only
  removes the Papyrus `WidgetInfo` struct, contradicting the dev-kit stub comment.
  `UnloadWidget` flips `widget.active=False` synchronously and queues one
  fire-and-forget SWF command; SWF-side unload is `loader.unloadAndStop()` with no
  `removeChild`, which does not remove a widget that reparented itself to the HUDMenu
  root. Toggle-off therefore needs a custom widget "self-remove" command + a finalize
  step that unloads/unregisters only while the HUD is open (see below).
- Widget layout (PosX/PosY/ScaleX/ScaleY/Opacity) persists in the framework quest's
  `WidgetInfo[]` struct array in the save; `RegisterWidget` reuses an existing struct
  and does NOT reset Scale/Opacity — a widget that was ever in a bad state can come
  back broken on a save until you force-repair layout after each load.
- Int `SendMessage` routes through the `HUDFramework_GenericUpdate` Message form's HUD
  notification text (lost while HUD is closed; buffered SWF-side if the widget isn't
  loaded yet, delivered on load). `SendMessageString` uses the F4SE native when present,
  else `ShowPerkVaultBoyOnHUD`.
- Framework pex logs `[HUDFramework]` warnings to Papyrus.0.log; SWF-side `trace()` is
  invisible in-game.

## The transport is lossy and throttled — minimize and stagger

Without the F4SE native path, every framework command (Load/Unload/SetPosition/Scale/
Opacity) is buffered Papyrus-side, `^`-batched, and dispatched at a **1 s throttle**
(`c_fCommandDispatchInterval`) via `Game.ShowPerkVaultBoyOnHUD` — the HUD notification
channel, which drops messages while the HUD is closed (MCM/Pip-Boy).

Symptom signature of overload: a per-widget gradient (first-registered widget fully
dead, middle one ignores position changes, last one works).

Working pattern:

- `RegisterWidget` always with `loadNow=False` / `autoload=False` (framework autoload
  races HUDMenu injection).
- Loads issued one widget at a time, ~1.5 s apart via real-time timers, only while
  `UI.IsMenuOpen("HUDMenu")`.
- Position/scale/opacity applied from a ~3 s post-load settle timer — at request time
  those commands hit a nonexistent clip and are dropped.
- Resync (wanted-vs-registered diff + schedule loads) on every
  `OnMenuOpenCloseEvent("HUDMenu", opening)`, on MCM setting changes, on quest init and
  player load game.

## Widget toggle-off (self-remove command + finalize timers)

Toggle-off cannot be a single call (see the `UnregisterWidget` caveat above). The
working pattern:

1. Off-branch: set a Papyrus-side "loaded" flag False (stops pushes), then if still
   registered: send a visibility-off message + a custom self-remove widget command that
   makes the clip stop its watchdog and `removeChild` itself from the HUDMenu root.
   Sends are guarded by `IsWidgetLoaded` so a stale self-remove can't buffer into a
   future load cycle.
2. **Registration is kept** until the HUD is open: a ~3 s finalize timer runs the
   self-remove command again + `UnloadWidget` + `UnregisterWidget`, and simply returns
   (leaving registration intact) if HUDMenu is closed — the next HUDMenu-open resync
   retries the whole sequence. This survives the MCM-closed transport drop because the
   retry state (registration) lives Papyrus-side, not in the lossy channel.
3. Toggling back on cancels the finalize timer; the load path also sends the
   self-remove command before its unload-reload so a ghost clip from an interrupted
   off-sequence self-removes before the fresh instance loads.

## Papyrus integration rules

- Compile-time stub `HUDFramework.psc` (from the dev kit's `Papyrus/`) lives with the
  build imports — **import only, never deploy its pex**.
- Guard every call behind `Game.GetFormFromFile(0x000F99, "HUDFramework.esm")` through a
  single accessor; unguarded HUDFramework-typed calls on a framework-less install log
  VM errors.
- `RegisterWidget(Self, "<Dir>/<Widget>.swf", x, y, loadNow, autoLoad)` — SWF path is
  relative to `Data\Interface` and doubles as the widget ID; owner must implement
  `HUD_WidgetLoaded(string)`.
- Non-temporary `SetWidgetPosition/Scale/Opacity` persist in HUDFramework's save data
  (which is why a settle-timer force-repair uses non-temporary setters — it repairs
  the stored struct too).

## Reference implementation

A working example of the same pattern in another mod: *Milking Human Kindness* (MHK) —
`MHK_ProxyHUDF.psc` + `Interface/MHK.swf` in that mod's archive.
