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

#version 450

layout(push_constant) uniform TransformBlock
{
    vec2 scale;
    vec2 translate;
    uint srgbTarget;
}
gTransform;

#ifdef AZOTH_RHI_IMGUI_VERTEX_STAGE

layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inColor;

layout(location = 0) out vec2 outUv;
layout(location = 1) out vec4 outColor;

void main()
{
    gl_Position = vec4((inPosition * gTransform.scale) + gTransform.translate, 0.0, 1.0);
    outUv       = inUv;
    outColor    = inColor;
}

#else

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec4 inColor;

layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform texture2D gImage;
layout(set = 0, binding = 1) uniform sampler gSampler;

vec3 SrgbToLinear(vec3 colour)
{
    const vec3 low  = colour / 12.92;
    const vec3 high = pow(max((colour + 0.055) / 1.055, vec3(0.0)), vec3(2.4));
    return mix(low, high, step(vec3(0.04045), colour));
}

void main()
{
    vec4 tint = inColor;
    if (gTransform.srgbTarget != 0u)
    {
        tint.rgb = SrgbToLinear(tint.rgb);
    }

    outColor = tint * texture(sampler2D(gImage, gSampler), inUv);
}

#endif
