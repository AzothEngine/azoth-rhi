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

struct Transform
{
    float2 scale;
    float2 translate;

    uint srgbTarget;
};

[[vk::push_constant]]
ConstantBuffer<Transform> gTransform;

struct TextureSet
{
    Texture2D image;
    SamplerState samp;
};

ParameterBlock<TextureSet> gTextureSet;

struct VertexInput
{
    float2 position : TEXCOORD0;
    float2 uv       : TEXCOORD1;
    float4 color    : TEXCOORD2;
};

struct VertexOutput
{
    float4 position : SV_Position;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR;
};

[shader("vertex")]
VertexOutput vertexMain(VertexInput input)
{
    VertexOutput output;
    output.position = float4((input.position * gTransform.scale) + gTransform.translate, 0.0, 1.0);
    output.uv       = input.uv;
    output.color    = input.color;

    return output;
}

float3 SrgbToLinear(float3 colour)
{
    const float3 low  = colour / 12.92;
    const float3 high = pow(max((colour + 0.055) / 1.055, 0.0), 2.4);

    return lerp(low, high, step(0.04045, colour));
}

[shader("fragment")]
float4 fragmentMain(VertexOutput input) : SV_Target
{
    float4 tint = input.color;
    if (gTransform.srgbTarget != 0)
    {
        tint.rgb = SrgbToLinear(tint.rgb);
    }

    return tint * gTextureSet.image.Sample(gTextureSet.samp, input.uv);
}
