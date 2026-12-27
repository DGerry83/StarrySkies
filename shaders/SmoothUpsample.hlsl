#define SMOOTH_DECLARE_UPSAMPLE_CB
#include "SmoothLayout.hlsli"

float3 SampleCoarseTap(float2 uv, float2 offsetTexels)
{
    const float3 s = SmoothCoarserTexture.SampleLevel(
        SmoothLinearSampler, uv + offsetTexels * InvCoarserSize, 0.0f).rgb;
    return all(isfinite(s)) ? s : float3(0.0f, 0.0f, 0.0f);
}

float4 main(float4 position : SV_POSITION) : SV_Target
{
    const float2 uv = position.xy * InvDestSize;

    float3 tent = SampleCoarseTap(uv, float2(-1.0f, -1.0f)) * (1.0f / 16.0f);
    tent += SampleCoarseTap(uv, float2(0.0f, -1.0f)) * (2.0f / 16.0f);
    tent += SampleCoarseTap(uv, float2(1.0f, -1.0f)) * (1.0f / 16.0f);
    tent += SampleCoarseTap(uv, float2(-1.0f, 0.0f)) * (2.0f / 16.0f);
    tent += SampleCoarseTap(uv, float2(0.0f, 0.0f)) * (4.0f / 16.0f);
    tent += SampleCoarseTap(uv, float2(1.0f, 0.0f)) * (2.0f / 16.0f);
    tent += SampleCoarseTap(uv, float2(-1.0f, 1.0f)) * (1.0f / 16.0f);
    tent += SampleCoarseTap(uv, float2(0.0f, 1.0f)) * (2.0f / 16.0f);
    tent += SampleCoarseTap(uv, float2(1.0f, 1.0f)) * (1.0f / 16.0f);

    const float3 origSample = SmoothSourceTexture.SampleLevel(
        SmoothLinearSampler, uv, 0.0f).rgb;
    const float3 orig = all(isfinite(origSample)) ? origSample : float3(0.0f, 0.0f, 0.0f);

    const float3 result = OriginalWeight * orig + CoarseWeight * tent;
    return float4(all(isfinite(result)) ? result : float3(0.0f, 0.0f, 0.0f), 1.0f);
}
