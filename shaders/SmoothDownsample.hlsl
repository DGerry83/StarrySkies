#include "SmoothLayout.hlsli"

float4 vs_main(uint vertexID : SV_VertexID) : SV_POSITION
{
    const float2 uv = float2((vertexID << 1) & 2, vertexID & 2);
    return float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
}

float3 SampleDownTap(float2 uv, float2 offsetTexels)
{
    const float3 s = SmoothSourceTexture.SampleLevel(
        SmoothLinearSampler, uv + offsetTexels * InvSourceSize, 0.0f).rgb;
    return all(isfinite(s)) ? s : float3(0.0f, 0.0f, 0.0f);
}

float4 main(float4 position : SV_POSITION) : SV_Target
{
    const float2 uv = position.xy * InvDestSize;

    float3 sum;
    if (all(abs(InvSourceSize - InvDestSize) < 1e-7f))
    {
        sum = SampleDownTap(uv, float2(-0.5f, -0.5f));
        sum += SampleDownTap(uv, float2(0.5f, -0.5f));
        sum += SampleDownTap(uv, float2(-0.5f, 0.5f));
        sum += SampleDownTap(uv, float2(0.5f, 0.5f));
        sum *= 0.25f;
    }
    else
    {
        sum = SampleDownTap(uv, float2(0.0f, 0.0f)) * 0.125f;
        sum += SampleDownTap(uv, float2(-1.0f, -1.0f)) * 0.125f;
        sum += SampleDownTap(uv, float2(1.0f, -1.0f)) * 0.125f;
        sum += SampleDownTap(uv, float2(-1.0f, 1.0f)) * 0.125f;
        sum += SampleDownTap(uv, float2(1.0f, 1.0f)) * 0.125f;
        sum += SampleDownTap(uv, float2(-2.0f, 0.0f)) * 0.0625f;
        sum += SampleDownTap(uv, float2(2.0f, 0.0f)) * 0.0625f;
        sum += SampleDownTap(uv, float2(0.0f, -2.0f)) * 0.0625f;
        sum += SampleDownTap(uv, float2(0.0f, 2.0f)) * 0.0625f;
        sum += SampleDownTap(uv, float2(-2.0f, -2.0f)) * 0.03125f;
        sum += SampleDownTap(uv, float2(2.0f, -2.0f)) * 0.03125f;
        sum += SampleDownTap(uv, float2(-2.0f, 2.0f)) * 0.03125f;
        sum += SampleDownTap(uv, float2(2.0f, 2.0f)) * 0.03125f;
    }

    const float3 result = max(sum - Threshold, 0.0f) * Intensity;
    return float4(all(isfinite(result)) ? result : float3(0.0f, 0.0f, 0.0f), 1.0f);
}
