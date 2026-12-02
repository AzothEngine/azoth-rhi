// Copyright (c) 2026 Ian Pike.
// SPDX-License-Identifier: LicenseRef-Azoth-Public-1.0 OR LicenseRef-Azoth-Commercial
//
// Licensed under the Azoth Public License, Version 1.0 (the "License"). You may
// not use this file except in compliance with the License. You may obtain a copy
// of the License in LICENSES/LicenseRef-Azoth-Public-1.0.txt or in a LICENSE
// file at the root of the repository or package that contains this file.
//
// Unless a Commercial License covers it, copying, modifying, distributing,
// deploying, installing, or running this file, or Training an AI System on it,
// with notice of the License accepts the License as its Section 8 provides. The
// License allows noncommercial use only, requires everything built from this
// file, including trained models and their weights, to be shared under the
// License with its source, and forbids Military Use and License Washing. Text
// and data mining of this file is reserved under Section 11.5 of the License.
//
// This file is provided "AS IS", WITHOUT WARRANTY OF ANY KIND. See the License
// for the terms governing it.
//
// Commercial licensing: ianpike98cs@gmail.com.

struct Constants
{
    uint2 dstSize;
    uint layerCount;

    uint encodeSrgb;
};

[[vk::push_constant]]
ConstantBuffer<Constants> gConstants;

struct ResampleSet
{
    Texture2DArray<float4> source;
    SamplerState sourceSampler;
    RWTexture2DArray<float4> destination;
};

ParameterBlock<ResampleSet> gResample;

float3 EncodeSrgb(float3 linearColour)
{
    const float3 lo = linearColour * 12.92;
    const float3 hi = (1.055 * pow(max(linearColour, 0.0), 1.0 / 2.4)) - 0.055;
    return select(linearColour <= 0.0031308, lo, hi);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void resampleMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= gConstants.dstSize.x || id.y >= gConstants.dstSize.y || id.z >= gConstants.layerCount)
    {
        return;
    }

    const float2 uv = (float2(id.xy) + 0.5) / float2(gConstants.dstSize);

    float4 texel = gResample.source.SampleLevel(gResample.sourceSampler, float3(uv, float(id.z)), 0.0);
    if (gConstants.encodeSrgb != 0)
    {
        texel.rgb = EncodeSrgb(texel.rgb);
    }

    gResample.destination[int3(id)] = texel;
}
