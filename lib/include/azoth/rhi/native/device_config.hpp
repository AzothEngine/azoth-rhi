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
#include "azoth/rhi/device/api_tags.hpp"

#include <cstddef>
#include <span>

namespace azo::rhi
{

	struct device_config_entry final
	{
		graphics_api_id api{};
		const void * config = nullptr;
	};

	using instance_config_entry = device_config_entry;

	namespace native
	{

		template <graphics_api_tag Api>
		struct device_config_for;

		template <graphics_api_tag Api>
		struct instance_config_for;

		template <class Config>
		struct device_config_lookup final
		{
			const Config * block = nullptr;
			bool malformed		 = false;
		};

		template <class Config>
		[[nodiscard]] constexpr device_config_lookup<Config> find_config_block(std::span<const device_config_entry> entries, graphics_api_id api) AZO_NOEXCEPT
		{
			for (const device_config_entry & entry : entries)
			{
				if (entry.api != api || entry.config == nullptr)
				{
					continue;
				}

				const auto * block = static_cast<const Config *>(entry.config);
				if (block->header.byteSize < sizeof(Config) || block->header.version != Config{}.header.version)
				{
					return device_config_lookup<Config>{
						.block	   = nullptr,
						.malformed = true,
					};
				}

				return device_config_lookup<Config>{
					.block	   = block,
					.malformed = false,
				};
			}

			return device_config_lookup<Config>{};
		}

		template <graphics_api_tag Api>
		[[nodiscard]] constexpr auto find_device_config(std::span<const device_config_entry> entries) AZO_NOEXCEPT
		{
			return find_config_block<typename device_config_for<Api>::config>(entries, Api::Id);
		}

		template <graphics_api_tag Api>
		[[nodiscard]] constexpr auto find_instance_config(std::span<const instance_config_entry> entries) AZO_NOEXCEPT
		{
			return find_config_block<typename instance_config_for<Api>::config>(entries, Api::Id);
		}

	} // namespace native

} // namespace azo::rhi
