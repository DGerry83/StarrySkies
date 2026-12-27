#ifndef STARRYSKIES_SMOOTH_LAYOUT_HLSLI
#define STARRYSKIES_SMOOTH_LAYOUT_HLSLI

Texture2D<float4> SmoothSourceTexture : register(t0);
SamplerState SmoothLinearSampler : register(s0);

#ifdef SMOOTH_DECLARE_UPSAMPLE_CB
Texture2D<float4> SmoothCoarserTexture : register(t1);

cbuffer SmoothUpsampleConstants : register(b0)
{
    float2 InvCoarserSize : packoffset(c0.x);
    float2 InvDestSize : packoffset(c0.z);
    float OriginalWeight : packoffset(c1.x);
    float CoarseWeight : packoffset(c1.y);
    float2 ReservedUp : packoffset(c1.z);
};
#else
cbuffer SmoothDownsampleConstants : register(b0)
{
    float2 InvSourceSize : packoffset(c0.x);
    float2 InvDestSize : packoffset(c0.z);
    float Threshold : packoffset(c1.x);
    float Intensity : packoffset(c1.y);
    float2 ReservedDown : packoffset(c1.z);
};
#endif

#endif
