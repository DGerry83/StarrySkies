#ifndef STARRYSKIES_COMPOSITE_LAYOUT_HLSLI
#define STARRYSKIES_COMPOSITE_LAYOUT_HLSLI

#if defined(THESTARS_CLASSIC_COMPOSITE_LAYOUT) || defined(THESTARS_LAYOUT_SOFT_COMPOSITE)

cbuffer ClassicCompositeConstants : register(b0)
{
    float2 ScreenSize : packoffset(c0.x);
    float2 InvScreenSize : packoffset(c0.z);
    float BloomThreshold : packoffset(c1.x);
    float BloomIntensity : packoffset(c1.y);
    float ExtinctionPreview : packoffset(c1.z);
    float DimmingPreview : packoffset(c1.w);
    int EnableTonemapping : packoffset(c2.x);
    int OutputSrgb : packoffset(c2.y);
    float2 ReservedPad : packoffset(c2.z);
};

Texture2D<float3> StarHDRTexture : register(t0);
SamplerState linearSampler : register(s0);
#ifdef THESTARS_LAYOUT_SOFT_COMPOSITE
Texture2D<float3> BloomTexture : register(t1);
#endif

#elif defined(THESTARS_LAYOUT_SOFT_PREFILTER)

cbuffer SoftPrefilterConstants : register(b0)
{
    float2 SourceSize : packoffset(c0.x);
    float2 InvSourceSize : packoffset(c0.z);
    float BloomThreshold : packoffset(c1.x);
    float BloomKnee : packoffset(c1.y);
    float2 OutputSize : packoffset(c1.z);
    float2 InvOutputSize : packoffset(c2.x);
    float2 ReservedPad : packoffset(c2.z);
};

Texture2D<float3> StarHDRTexture : register(t0);
SamplerState linearSampler : register(s0);

#elif defined(THESTARS_LAYOUT_SOFT_BLUR)

cbuffer SoftBlurConstants : register(b0)
{
    float2 TexelSize : packoffset(c0.x);
    float BloomSpread : packoffset(c0.z);
    float Pad : packoffset(c0.w);
};

Texture2D<float3> InputTexture : register(t0);
SamplerState linearSampler : register(s0);

#endif

#endif
