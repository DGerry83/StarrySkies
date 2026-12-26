#include "ShaderLayout.hlsli"
#include "StarMotion.pixel.hlsl"

struct StarSplatPixelOutput
{
    float4 Scene : SV_Target0;
    float4 Motion : SV_Target1;
};

StarSplatPixelOutput main(StarSplatVarying input)
{
    StarSplatPixelOutput output;
    output.Scene = float4(0.0f, 0.0f, 0.0f, 0.0f);
    output.Motion = float4(0.0f, 0.0f, 0.0f, 0.0f);

    const float sigmaSq = input.SigmaPx * input.SigmaPx;
    if (!(sigmaSq > 0.0f) || !isfinite(sigmaSq) || !isfinite(FadeRGBA.a) || !all(isfinite(input.ColorPeak)))
    {
        return output;
    }

    const float2 deltaPx = input.Position.xy - input.StarCenterPx;
    const float falloff = exp(-0.5f * dot(deltaPx, deltaPx) / sigmaSq);
    const float rawAlpha = falloff * FadeRGBA.a;
    if (!isfinite(rawAlpha))
    {
        return output;
    }
    const float alpha = saturate(rawAlpha);

    output.Scene = float4(input.ColorPeak, alpha);
    output.Motion = MakeStarMotionOutput(input.MotionRG, alpha);
    return output;
}
