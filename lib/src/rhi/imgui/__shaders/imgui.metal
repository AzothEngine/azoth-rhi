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

#include <metal_stdlib>

using namespace metal;

struct Transform
{
	float2 scale;
	float2 translate;

	uint srgbTarget;
};

struct TextureSet
{
	texture2d<float> image [[id(0)]];
	sampler samp [[id(1)]];
};

struct VertexInput
{
	float2 position [[attribute(0)]];
	float2 uv [[attribute(1)]];
	float4 color [[attribute(2)]];
};

struct VertexOutput
{
	float4 position [[position]];
	float2 uv;
	float4 color;
};

vertex VertexOutput vertexMain(VertexInput input [[stage_in]], constant Transform & transform [[buffer(0)]])
{
	VertexOutput output;
	output.position = float4((input.position * transform.scale) + transform.translate, 0.0, 1.0);
	output.uv		= input.uv;
	output.color	= input.color;
	return output;
}

static float3 SrgbToLinear(float3 colour)
{
	const float3 low  = colour / 12.92f;
	const float3 high = pow(max((colour + 0.055f) / 1.055f, float3(0.0f)), float3(2.4f));
	return mix(low, high, step(float3(0.04045f), colour));
}

fragment float4 fragmentMain(
	VertexOutput input [[stage_in]], constant Transform & transform [[buffer(0)]], device TextureSet & set [[buffer(1)]])
{
	float4 tint = input.color;
	if (transform.srgbTarget != 0)
	{
		tint.rgb = SrgbToLinear(tint.rgb);
	}

	return tint * set.image.sample(set.samp, input.uv);
}
