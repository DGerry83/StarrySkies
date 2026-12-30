#ifndef STARRYSKIES_SHADER_LAYOUT_HLSLI
#define STARRYSKIES_SHADER_LAYOUT_HLSLI

struct StarData
{
    uint SourceId;
    float DistancePc;
    uint SpectralType;
    uint Flags;
    float3 Direction;
    float ApparentMagnitude;
    float3 Color;
    float TemperatureK;
};

static const float kStarSplatPi = 3.14159265f;
static const float kArcminPerRadian = 10800.0f;
static const float kMinSigmaPixels = 0.5f;
static const float kMaxSigmaPixels = 100.0f;
static const float kPsfFootprintSigmas = 3.5f;
static const int kStarSizeModeAngular = 0;

StructuredBuffer<StarData> StarCatalog : register(t0);
Texture2D<float> CloudTransmittance : register(t1);
SamplerState CloudTransmittanceSampler : register(s0);

cbuffer StarSplatConstants : register(b0)
{
    float4 CurrentViewProj0 : packoffset(c0.x);
    float4 CurrentViewProj1 : packoffset(c1.x);
    float4 CurrentViewProj2 : packoffset(c2.x);
    float4 CurrentViewProj3 : packoffset(c3.x);
    float4 PreviousViewProj0 : packoffset(c4.x);
    float4 PreviousViewProj1 : packoffset(c5.x);
    float4 PreviousViewProj2 : packoffset(c6.x);
    float4 PreviousViewProj3 : packoffset(c7.x);
    float4 CurrentSkyRow0 : packoffset(c8.x);
    float4 CurrentSkyRow1 : packoffset(c9.x);
    float4 CurrentSkyRow2 : packoffset(c10.x);
    float4 PreviousSkyRow0 : packoffset(c11.x);
    float4 PreviousSkyRow1 : packoffset(c12.x);
    float4 PreviousSkyRow2 : packoffset(c13.x);
    float2 TargetSize : packoffset(c14.x);
    float InvTanHalfFovY : packoffset(c14.z);
    int StarSizeMode : packoffset(c14.w);
    float Exposure : packoffset(c15.x);
    float AngularSigmaArcmin : packoffset(c15.y);
    float LegacyPixelSigma : packoffset(c15.z);
    uint CatalogCount : packoffset(c15.w);
    float4 FadeRGBA : packoffset(c16.x);
    float2 CloudTransmittanceUvScale : packoffset(c17.x);
    uint CloudTransmittanceEnabled : packoffset(c17.z);
    float CloudTransmittancePadding : packoffset(c17.w);
};

struct StarSplatVarying
{
    float4 Position : SV_POSITION;
    nointerpolation float3 ColorPeak : TEXCOORD0;
    nointerpolation float2 StarCenterPx : TEXCOORD1;
    nointerpolation float SigmaPx : TEXCOORD2;
    nointerpolation float2 MotionRG : TEXCOORD3;
};

#endif
