#include "ShaderLayout.hlsli"

float3 RotateBySkyRows(float3 d, float4 row0, float4 row1, float4 row2)
{
    return float3(
        d.x * row0.x + d.y * row1.x + d.z * row2.x,
        d.x * row0.y + d.y * row1.y + d.z * row2.y,
        d.x * row0.z + d.y * row1.z + d.z * row2.z);
}

float4 ClipFromDirection(float3 d, float4 row0, float4 row1, float4 row2)
{
    return float4(
        d.x * row0.x + d.y * row1.x + d.z * row2.x,
        d.x * row0.y + d.y * row1.y + d.z * row2.y,
        d.x * row0.z + d.y * row1.z + d.z * row2.z,
        d.x * row0.w + d.y * row1.w + d.z * row2.w);
}

float ComputeSigmaPixels()
{
    const float angularSigmaPx = AngularSigmaArcmin
        * (kStarSplatPi / kArcminPerRadian) * TargetSize.y
        * 0.5f * InvTanHalfFovY;
    float rawSigma = (StarSizeMode == kStarSizeModeAngular) ? angularSigmaPx : LegacyPixelSigma;
    if (!isfinite(rawSigma))
    {
        rawSigma = kMinSigmaPixels;
    }
    return clamp(rawSigma, kMinSigmaPixels, kMaxSigmaPixels);
}

StarSplatVarying CulledVertexOutput()
{
    StarSplatVarying output;
    output.Position = float4(2.0f, 2.0f, 1.0f, 1.0f);
    output.ColorPeak = float3(0.0f, 0.0f, 0.0f);
    output.StarCenterPx = float2(0.0f, 0.0f);
    output.SigmaPx = kMinSigmaPixels;
    output.MotionRG = float2(0.0f, 0.0f);
    return output;
}

StarSplatVarying main(uint vertexID : SV_VertexID, uint instanceID : SV_InstanceID)
{
    if (instanceID >= CatalogCount || vertexID >= 6u)
    {
        return CulledVertexOutput();
    }

    const StarData star = StarCatalog[instanceID];
    if (!all(isfinite(star.Direction)) || !isfinite(star.ApparentMagnitude) || !all(isfinite(star.Color)))
    {
        return CulledVertexOutput();
    }
    if (!isfinite(InvTanHalfFovY) || InvTanHalfFovY <= 0.0f
        || !isfinite(TargetSize.x) || TargetSize.x <= 0.0f
        || !isfinite(TargetSize.y) || TargetSize.y <= 0.0f
        || !isfinite(Exposure) || !all(isfinite(FadeRGBA)))
    {
        return CulledVertexOutput();
    }

    const float sigmaPx = ComputeSigmaPixels();
    const float halfExtentPx = kPsfFootprintSigmas * sigmaPx;

    const float3 currentSkyDir = RotateBySkyRows(star.Direction, CurrentSkyRow0, CurrentSkyRow1, CurrentSkyRow2);
    const float4 currentClip = ClipFromDirection(currentSkyDir, CurrentViewProj0, CurrentViewProj1, CurrentViewProj2);
    if (!all(isfinite(currentClip)) || currentClip.w <= 0.0f)
    {
        return CulledVertexOutput();
    }

    const float2 currentNdc = currentClip.xy / currentClip.w;
    const float2 centerPx = float2(
        (currentNdc.x * 0.5f + 0.5f) * TargetSize.x,
        (0.5f - currentNdc.y * 0.5f) * TargetSize.y);
    if (!isfinite(centerPx.x) || !isfinite(centerPx.y)
        || centerPx.x < -halfExtentPx || centerPx.x > TargetSize.x + halfExtentPx
        || centerPx.y < -halfExtentPx || centerPx.y > TargetSize.y + halfExtentPx)
    {
        return CulledVertexOutput();
    }

    const float3 previousSkyDir = RotateBySkyRows(star.Direction, PreviousSkyRow0, PreviousSkyRow1, PreviousSkyRow2);
    const float4 previousClip = ClipFromDirection(previousSkyDir, PreviousViewProj0, PreviousViewProj1, PreviousViewProj2);
    float2 motionRG = float2(0.0f, 0.0f);
    if (all(isfinite(previousClip)) && previousClip.w > 0.0f)
    {
        const float2 previousNdc = previousClip.xy / previousClip.w;
        const float2 candidateMotion = float2(
            (currentNdc.x - previousNdc.x) * -0.5f,
            (currentNdc.y - previousNdc.y) * 0.5f);
        if (isfinite(candidateMotion.x) && isfinite(candidateMotion.y))
        {
            motionRG = candidateMotion;
        }
    }

    const float sigmaSq = sigmaPx * sigmaPx;
    const float flux = pow(10.0f, -0.4f * star.ApparentMagnitude);
    const float3 colorPeak = star.Color * FadeRGBA.rgb * flux * exp2(Exposure) / (2.0f * kStarSplatPi * sigmaSq);
    if (!isfinite(flux) || !all(isfinite(colorPeak)))
    {
        return CulledVertexOutput();
    }

    const float u = (vertexID == 1u || vertexID == 4u || vertexID == 5u) ? 1.0f : 0.0f;
    const float v = (vertexID == 2u || vertexID == 3u || vertexID == 5u) ? 1.0f : 0.0f;
    const float2 signedCorner = float2(u, v) * 2.0f - 1.0f;
    const float2 posPx = centerPx + signedCorner * halfExtentPx;

    StarSplatVarying output;
    output.Position = float4(
        posPx.x / TargetSize.x * 2.0f - 1.0f,
        1.0f - posPx.y / TargetSize.y * 2.0f,
        1.0f,
        1.0f);
    output.ColorPeak = colorPeak;
    output.StarCenterPx = centerPx;
    output.SigmaPx = sigmaPx;
    output.MotionRG = motionRG;
    return output;
}
