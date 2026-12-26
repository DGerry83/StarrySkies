#ifndef STARRYSKIES_STAR_MOTION_PIXEL_HLSLI
#define STARRYSKIES_STAR_MOTION_PIXEL_HLSLI

float4 MakeStarMotionOutput(float2 motionRG, float alpha)
{
    if (!all(isfinite(motionRG)))
    {
        return float4(0.0f, 0.0f, 0.0f, 0.0f);
    }
    return float4(motionRG, 0.0f, alpha);
}

#endif
