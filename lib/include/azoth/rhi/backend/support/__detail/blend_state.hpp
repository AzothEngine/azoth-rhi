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

#pragma once

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/resources/pipeline.hpp"

#include <cstdint>

namespace azo::rhi::detail_rhi
{
	// Slots past attachmentCount get blending off and every channel written on every backend.
	[[nodiscard]] constexpr color_blend_attachment_desc blend_attachment_for(const blend_state_desc & blend, const std::uint32_t slot) AZO_NOEXCEPT
	{
		return slot < blend.attachmentCount && slot < blend.attachments.size() ? at(blend.attachments, slot) : color_blend_attachment_desc{};
	}
} // namespace azo::rhi::detail_rhi
