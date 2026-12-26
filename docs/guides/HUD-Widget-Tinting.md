# HUD Widgets — Escaping the Crosshair Tint & Custom Stage Tinting

How HUDFramework meter widgets stop inheriting the crosshair color, and how reliable
value-based coloring works. General to any HUDFramework widget — verified over nine
in-game playtest rounds.

---

## 1. The problem: ancestor color-transform inheritance

### How HUDFramework hosts widgets

HUDFramework 1.0f's SWF (`HUDFramework.swf`, injected into HUDMenu) adds every loaded
widget clip to its own `widgetContainer`, which it parents to:

- `HUDMenu.BottomCenterGroup_mc.CompassWidget_mc.CompassBar_mc` normally, or
- `HUDMenu.CenterGroup_mc.HUDCrosshair_mc.CrosshairBase_mc` in Power Armor
  (and it re-parents widgets between these on PA surface switches).

### How the tint leaks in

In Scaleform/Flash, a clip's `colorTransform` **concatenates down the display list**:
a child's final rendered color is the product of every ancestor's transform. Fallout 4
applies a colorize transform to the compass/crosshair branch of HUDMenu — that's how the
crosshair turns red over hostiles, amber over owned items, etc. Anything parented under
that branch (including HUDFramework's `widgetContainer`) inherits the transform.

Observed symptom: widget icons change color with crosshair state; white/grey layers
render dark red; per-stage colors get multiplied into illegibility.

This is a **known HUDFramework limitation** — the Companion Status Enhanced author
documents the same issue ("HUDFramework attaches itself to the crosshair; anything that
changes crosshair color affects attached widgets") and considers it unfixable *within*
the framework. It isn't fixable framework-side, but it is fixable widget-side.

## 2. The fix: reparent the widget out of the tinted subtree

The widget removes itself from HUDFramework's container and re-parents to the **HUDMenu
root** (`stage.getChildAt(0)`) — the same level as the HP/AP bars, which visibly do not
follow crosshair tinting:

```actionscript
private function onAddedToStage(e:Event):void {
    if (_reparented || stage == null || parent == null) return;
    escapeToRoot();
}

private function escapeToRoot():void {
    var oldParent:DisplayObjectContainer = parent;
    var globalPos:Point = oldParent.localToGlobal(new Point(x, y));
    var root:DisplayObjectContainer = stage.getChildAt(0) as DisplayObjectContainer;
    if (root == null || root == oldParent) return;
    oldParent.removeChild(this);
    root.addChild(this);
    _hudRoot = root;
    _globalX = globalPos.x;
    _globalY = globalPos.y;
    applyGlobal();
    // ... start ENTER_FRAME watchdog, loaderInfo UNLOAD cleanup
}
```

Key detail: the position is converted **through the live parent chain**
(`oldParent.localToGlobal` → `root.globalToLocal`), never assumed. See §3 for why.

Two defensive details that make this survivable in practice:

- **Re-escape on framework re-parenting.** HUDFramework re-adds widgets to its container
  on Power Armor surface switches (`targetSurface.addChild(widget)`). The ENTER_FRAME
  watchdog checks `parent != _hudRoot` and escapes again.
- **Cleanup on unload/off.** A `loaderInfo` UNLOAD listener removes the clip from the
  root as a backstop, but the primary teardown is a custom widget self-remove command:
  Papyrus sends it before unloading because the framework's `loader.unloadAndStop()`
  cannot be relied on to remove a clip that escaped its container. See
  `HUDFramework-Integration.md` §"Widget toggle-off".

## 3. The positioning trap (and why the widget owns its position)

Reparenting exposed a second, subtler problem that initially flung icons offscreen:

HUDFramework's `positionWidget()` computes `widgetContainer.globalToLocal(x, y)` and
writes the result into the clip's `x`/`y`. So **framework position writes are in
widgetContainer-local space**. The framework *tries* to make that equal to global space
by stamping the inverse of the surface's transform onto `widgetContainer`
(`updateTransformationMatrix`) — but it only does so when the surface transform is
non-identity, so the equivalence cannot be relied on.

An ENTER_FRAME watchdog that interprets external `x`/`y` writes therefore mis-reads the
coordinate space, and any sub-pixel/twip rounding drift compounds it — the clip "walks"
offscreen over a few frames. (Symptom: icons appeared, then each vanished when its
post-load settle timer fired `SetWidgetPosition`.)

**Solution: the widget owns its position.** Position changes are delivered as *data*,
not display-list writes:

- Papyrus sends `hud.SendMessage(widgetID, <POS_COMMAND>, x, y)` (global screen coords)
  whenever the position changes and on the post-load settle timer. GenericUpdate
  messages are buffered by the framework and delivered on load completion, so they
  can't be lost the way `SetWidgetPosition` commands can.
- The widget stores `_globalX`/`_globalY` from that command and applies them via
  `_hudRoot.globalToLocal`.
- The watchdog simply **re-applies the stored position** (0.5 px tolerance, to ignore
  GFx twip rounding) whenever anything else writes `x`/`y` — foreign writes are treated
  as noise to override, never interpreted.

`SetWidgetPosition` is still sent alongside (it maintains the framework's own struct,
which is used for initial placement at load-complete time), but the widget no longer
depends on it.

## 4. How custom tinting works

With the ancestor transform gone, the widget's own colors render truthfully. A simple,
proven color system:

### Structure: two layers + mask

```
iconBg     — full icon silhouette, white @ ~0.18 alpha (the "empty" track; renders as
             neutral grey once untinted)
iconFill   — full icon silhouette, redrawn in the stage color @ 1.0 alpha
fillMask   — black rect; iconFill.mask = fillMask
```

Fill height: `fillMask.height = pct * ICON_H; fillMask.y = ICON_H - fillMask.height` —
a bottom-anchored mask, so the colored layer fills upward as the value rises.

### Tint = redraw, not transform

Color changes are done by **redrawing** the fill layer with `beginFill(color)`:

```actionscript
private function setValue(v:Number):void {
    var pct:Number = Math.max(0, Math.min(1000, v)) / 1000;
    fillMask.height = Math.max(0.01, pct * ICON_H);
    fillMask.y = ICON_H - fillMask.height;
    iconFill.graphics.clear();
    IconArt.draw(iconFill.graphics, iconKind, colorFor(v), 1.0);
}
```

Not `colorTransform`, because (a) a transform on a masked clip behaves inconsistently in
GFx, and (b) redrawing a ~300-point polyline is trivially cheap and gives exact colors.

### Stage colors (vanilla-picked palette, as an example)

| Value band (of 0–1000) | Color |
|---|---|
| ≥ 500 | `0x14FF17` green |
| 300–499 | `0xFFFF3F` yellow |
| 100–299 | `0xFFB418` orange |
| < 100 | `0xFF5C3A` red |

Pick thresholds to mirror the debuff tiers of whatever the widget tracks. (If a tracked
value is inverted — e.g. a "tiredness" AV where high = bad — invert it to a "wellness"
value at the Papyrus push source so the same bands apply to every widget.)

### Data path

Papyrus pushes from a small set of chokepoints (plus a ~3 s post-load settle timer) via
`hud.SendMessage(widgetID, <VALUE_COMMAND>, value)` → framework routes by widget ID →
`processMessage("<VALUE_COMMAND>", params)` → handler with `Number(params[0])`.
Note: int commands arrive as **strings** in `processMessage`.

## 5. Fallbacks if tint ever regresses (e.g. game update moves the transform to HUDMenu root)

1. **Per-frame counter-tint:** read `parent.transform.concatenatedColorTransform`, set
   the widget's own `colorTransform` to its inverse (mult′ = 1/mult,
   offset′ = −offset/mult). Breaks if a parent zeroes a channel.
2. **Stage-based icon swap:** ship alternate artwork per stage and switch on push value
   instead of recoloring. The message channel already carries everything needed.
