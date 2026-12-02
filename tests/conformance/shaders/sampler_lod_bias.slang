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

// Unused. It takes buffer 0 on Metal and space0 on D3D12 so the set lands at the binding ABI's set 0.
struct Push { float4 unused; };
[[vk::push_constant]] ConstantBuffer<Push> gPush;

struct LevelSet
{
    Texture2D<float> levels;
    SamplerState samp;
};

ParameterBlock<LevelSet> gLevels;

struct VertexOut
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

[shader("vertex")]
VertexOut vertexMain(uint id : SV_VertexID)
{
    float2 corner = float2(float((id << 1) & 2), float(id & 2));
    VertexOut o;
    o.position = float4(corner * 2.0 - 1.0, 0.0, 1.0);
    o.uv = corner;
    return o;
}

[shader("fragment")]
float4 fragmentMain(VertexOut i) : SV_Target
{
    return float4(gLevels.levels.Sample(gLevels.samp, i.uv), 0.0, 0.0, 1.0);
}
