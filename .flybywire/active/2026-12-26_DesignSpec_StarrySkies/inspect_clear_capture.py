import sys

sys.path.insert(0, "D:/RenderDocWorkflows/FO4_NaN_Pixel_Investigation/renderdoc-mcp/src")

from renderdoc_mcp.session import get_session
from renderdoc_mcp.util import rd


def scalar_fields(obj):
    result = {}
    for name in dir(obj):
        if name.startswith("_"):
            continue
        try:
            value = getattr(obj, name)
        except Exception:
            continue
        if isinstance(value, (str, int, float, bool)):
            result[name] = value
        elif name.lower() in {
            "unit", "units", "resulttype", "category", "uuid",
            "sourcecolorblend", "destcolorblend", "colorblendop",
            "sourcealphablend", "destalphablend", "alphablendop", "logicop",
            "source", "destination", "operation",
            "depthfunc", "fillmode", "cullmode", "conservativeraster",
            "frontface", "backface",
        }:
            result[name] = str(value)
    return result


session = get_session()
print("open", session.open("D:/FalloutRenderDocDumps/StarsVisible.rdc"))
controller = session.controller

counters = controller.EnumerateCounters()
for counter in counters:
    info = controller.DescribeCounter(counter)
    print("counter", counter, scalar_fields(info))

results = controller.FetchCounters(counters)
for result in results:
    if result.eventId in {15716, 15746, 15761, 17405, 17426}:
        print("value", result.eventId, result.counter, result.value.d, scalar_fields(result))
    if result.eventId == 15746 and result.counter in {2, 3, 5, 6, 7, 8, 12}:
        print("coverage", result.eventId, result.counter, scalar_fields(result.value))

action = session.get_action(15746)
print("action", scalar_fields(action))
print("action_methods", [name for name in dir(action) if "time" in name.lower() or "duration" in name.lower()])

controller.SetFrameEvent(15746, True)
state = controller.GetPipelineState()
print("pipeline_methods", [name for name in dir(state) if name.startswith("Get")])
for index, blend in enumerate(state.GetColorBlends()):
    print("blend", index, scalar_fields(blend))
    if index == 0:
        print("blend_color_equation", scalar_fields(blend.colorBlend))
        print("blend_alpha_equation", scalar_fields(blend.alphaBlend))
print("depth", scalar_fields(state.GetDepthTestState()))
print("raster", scalar_fields(state.GetRasterState()))
print("viewport", scalar_fields(state.GetViewport(0)))

session.close()
session.shutdown()
rd.ShutdownReplay()
