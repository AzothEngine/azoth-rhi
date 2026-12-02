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

#include "azoth/rhi/resources/binding_abi.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/device/device.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace azo::rhi
{
	native_binding native_binding_for(
		const graphics_api_id api, const binding_tier tier, const shader_abi_layout & layout, const std::uint32_t set, const std::uint32_t binding) AZO_NOEXCEPT
	{
		if (set >= layout.sets.size())
		{
			return {};
		}

		if (api == vulkan_api::Id)
		{
			for (const descriptor_binding & entry : azo::rhi::detail_rhi::at(layout.sets, set).bindings)
			{
				if (entry.binding == binding)
				{
					return native_binding{
						.resource =
							native_slot{
								.space = set,
								.index = binding,
								.klass = native_slot_class::eBinding,
							},
						.exists = true,
					};
				}
			}

			return {};
		}

		if (is_metal_family(api) && tier >= binding_tier::eUnbounded)
		{
			std::uint32_t member = 0;
			for (const descriptor_binding & entry : azo::rhi::detail_rhi::at(layout.sets, set).bindings)
			{
				if (entry.binding == binding)
				{
					native_binding result
					{
						.resource =
							native_slot{
								.space = metal_argument_buffer_index_for_set(set),
								.index = member,
								.klass = native_slot_class::eArgumentBufferMember,
							},
						.exists = true,
					};

					if (entry.type == descriptor_type::eCombinedImageSampler)
					{
						result.sampler = native_slot{
							.space = metal_argument_buffer_index_for_set(set),
							.index = member + 1,
							.klass = native_slot_class::eArgumentBufferMember,
						};
						result.hasSampler = true;
					}

					return result;
				}

				member += (entry.type == descriptor_type::eCombinedImageSampler ? 2u : 1u) * std::max(entry.count, 1u);
			}

			return {};
		}

		if (is_metal_family(api))
		{
			if (set != 0)
			{
				return {};
			}

			for (const descriptor_binding & entry : azo::rhi::detail_rhi::at(layout.sets, set).bindings)
			{
				if (entry.binding == binding)
				{
					const native_slot_class klass = detail_rhi::abi_metal_class(entry.type);
					native_binding result
					{
						.resource =
							native_slot{
								.space = 0,
								.index = binding,
								.klass = klass,
							},
						.exists = true,
					};

					if (entry.type == descriptor_type::eCombinedImageSampler)
					{
						result.sampler = native_slot{
							.space = 0,
							.index = binding,
							.klass = native_slot_class::eSampler,
						};
						result.hasSampler = true;
					}

					return result;
				}
			}

			return {};
		}

		if (api != d3d12_api::Id)
		{
			return {};
		}

		std::uint32_t bindlessSpace = static_cast<std::uint32_t>(layout.sets.size()) + 1;

		for (std::size_t setIndex = 0; setIndex < layout.sets.size(); ++setIndex)
		{
			std::uint32_t constantBufferRegister  = 0;
			std::uint32_t shaderResourceRegister  = 0;
			std::uint32_t unorderedAccessRegister = 0;
			std::uint32_t samplerRegister		  = 0;

			for (const descriptor_binding & entry : azo::rhi::detail_rhi::at(layout.sets, setIndex).bindings)
			{
				const bool wanted			  = setIndex == set && entry.binding == binding;
				const native_slot_class klass = detail_rhi::abi_d3d12_class(entry.type);

				if (entry.flags.contains(descriptor_binding_flag::eBindless))
				{
					const std::uint32_t space = bindlessSpace;
					++bindlessSpace;

					if (wanted)
					{
						return native_binding{
							.resource =
								native_slot{
									.space = space,
									.index = 0,
									.klass = klass,
								},
							.exists = true,
						};
					}

					continue;
				}

				std::uint32_t * counter = &shaderResourceRegister;
				switch (klass)
				{
				case native_slot_class::eConstantBuffer:  counter = &constantBufferRegister; break;
				case native_slot_class::eUnorderedAccess: counter = &unorderedAccessRegister; break;
				case native_slot_class::eSampler:		  counter = &samplerRegister; break;
				default:								  break;
				}

				const std::uint32_t taken = *counter;
				*counter += entry.count;

				std::uint32_t samplerTaken = 0;
				bool tookSampler		   = false;
				if (entry.type == descriptor_type::eCombinedImageSampler)
				{
					samplerTaken = samplerRegister;
					samplerRegister += entry.count;
					tookSampler = true;
				}

				if (wanted)
				{
					const std::uint32_t space = d3d12_register_space_for_set(static_cast<std::uint32_t>(setIndex));
					native_binding result
					{
						.resource =
							native_slot{
								.space = space,
								.index = taken,
								.klass = klass,
							},
						.exists = true,
					};
					if (tookSampler)
					{
						result.sampler = native_slot{
							.space = space,
							.index = samplerTaken,
							.klass = native_slot_class::eSampler,
						};
						result.hasSampler = true;
					}

					return result;
				}
			}
		}

		return {};
	}

	shader_binding_disagreement check_shader_binding_map(
		const graphics_api_id api, const binding_tier tier, const shader_abi_layout & layout, const shader_binding_map & map) AZO_NOEXCEPT
	{
		if (map.bindings.empty())
		{
			return map.abi == ShaderAbiVersion ? shader_binding_disagreement{}
											   : shader_binding_disagreement{
													 .found			  = true,
													 .wrongAbiVersion = true,
												 };
		}

		for (const shader_binding_entry & entry : map.bindings)
		{
			const native_binding expected = native_binding_for(api, tier, layout, entry.set, entry.binding);
			if (!expected.exists)
			{
				return shader_binding_disagreement{
					.found			 = true,
					.set			 = entry.set,
					.binding		 = entry.binding,
					.declared		 = entry.resource,
					.unknownToLayout = true,
				};
			}

			const bool samplerAgrees = entry.hasSampler == expected.hasSampler && (!entry.hasSampler || entry.sampler == expected.sampler);
			if (entry.resource != expected.resource || !samplerAgrees)
			{
				return shader_binding_disagreement{
					.found	  = true,
					.set	  = entry.set,
					.binding  = entry.binding,
					.declared = entry.resource,
					.expected = expected.resource,
				};
			}
		}

		return {};
	}
} // namespace azo::rhi
