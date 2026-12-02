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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/binding_abi.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/native_slot.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/core/stl/array.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <span>

namespace rhi = azo::rhi;

namespace
{

	struct fixture final
	{
		azo::array<rhi::push_constant_range, 1> pushConstants
		{
			rhi::push_constant_range{
				.stages = rhi::shader_stage::eVertex,
				.offset = 0,
				.size	= 64,
			},
		};

		azo::array<rhi::descriptor_binding, 4> set0
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eUniformBuffer,
			},
			rhi::descriptor_binding{
				.binding = 1,
				.type	 = rhi::descriptor_type::eTextureSRV,
				.count	 = 3,
			},
			rhi::descriptor_binding{
				.binding = 2,
				.type	 = rhi::descriptor_type::eSampler,
			},
			rhi::descriptor_binding{
				.binding = 3,
				.type	 = rhi::descriptor_type::eCombinedImageSampler,
			},
		};

		azo::array<rhi::descriptor_binding, 3> set1
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eStorageBuffer,
			},
			rhi::descriptor_binding{
				.binding = 1,
				.type	 = rhi::descriptor_type::eUniformBuffer,
			},
			rhi::descriptor_binding{
				.binding = 2,
				.type	 = rhi::descriptor_type::eTextureSRV,
				.count	 = 128,
				.flags	 = rhi::descriptor_binding_flag::eBindless,
			},
		};

		azo::array<rhi::descriptor_set_layout_desc, 2> sets
		{
			rhi::descriptor_set_layout_desc{ .bindings = set0 },
			rhi::descriptor_set_layout_desc{ .bindings = set1 },
		};

		[[nodiscard]] rhi::shader_abi_layout layout() const AZO_NOEXCEPT
		{
			return rhi::shader_abi_layout{
				.sets		   = sets,
				.pushConstants = pushConstants,
			};
		}
	};

	TEST(BindingAbi, VulkanAddressesABindingByThePairItWasDeclaredWith)
	{
		const ::fixture fixture;

		const rhi::native_binding first = rhi::native_binding_for(rhi::vulkan_api::Id, rhi::binding_tier::eBasic, fixture.layout(), 1, 2);
		ASSERT_TRUE(first.exists);
		EXPECT_EQ(first.resource.space, 1u);
		EXPECT_EQ(first.resource.index, 2u);
		EXPECT_EQ(first.resource.klass, rhi::native_slot_class::eBinding);
		EXPECT_FALSE(first.hasSampler);
	}

	TEST(BindingAbi, PushConstantsSitInASpaceNoDescriptorSetUses)
	{
		const ::fixture fixture;

		const rhi::native_binding uniform = rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), 0, 0);
		ASSERT_TRUE(uniform.exists);
		EXPECT_EQ(uniform.resource.klass, rhi::native_slot_class::eConstantBuffer);
		EXPECT_EQ(uniform.resource.space, rhi::d3d12_register_space_for_set(0));
		EXPECT_NE(uniform.resource.space, rhi::PushConstantRegisterSpace) << "a set must not share the push constant space";
		EXPECT_EQ(uniform.resource.index, 0u) << "push constants must not push this up";
	}

	TEST(BindingAbi, EachSetGetsItsOwnRegisterSpaceAndCountsFromZero)
	{
		const ::fixture fixture;

		const rhi::native_binding second = rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), 1, 1);
		ASSERT_TRUE(second.exists);
		EXPECT_EQ(second.resource.klass, rhi::native_slot_class::eConstantBuffer);
		EXPECT_EQ(second.resource.space, rhi::d3d12_register_space_for_set(1));
		EXPECT_EQ(second.resource.index, 0u) << "counting restarts inside each set";
	}

	TEST(BindingAbi, ABindingIsUnmovedByChangesToAnotherSet)
	{
		const ::fixture fixture;
		const rhi::native_binding before = rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), 1, 1);

		azo::array widened
		{
			fixture.set0.at(0),
			fixture.set0.at(1),
			fixture.set0.at(2),
			fixture.set0.at(3),
			rhi::descriptor_binding{
				.binding = 4,
				.type	 = rhi::descriptor_type::eUniformBuffer,
			},
		};
		azo::array sets
		{
			rhi::descriptor_set_layout_desc{ .bindings = widened },
			rhi::descriptor_set_layout_desc{ .bindings = fixture.set1 },
		};
		const rhi::shader_abi_layout grown
		{
			.sets		   = sets,
			.pushConstants = fixture.pushConstants,
		};

		const rhi::native_binding after = rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, grown, 1, 1);
		ASSERT_TRUE(after.exists);
		EXPECT_EQ(after.resource, before.resource) << "a binding added to set 0 moved a binding in set 1";
	}

	TEST(BindingAbi, AnArrayAdvancesTheCounterByItsCount)
	{
		const ::fixture fixture;

		const rhi::native_binding array = rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), 0, 1);
		ASSERT_TRUE(array.exists);
		EXPECT_EQ(array.resource.index, 0u);

		const rhi::native_binding combined = rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), 0, 3);
		ASSERT_TRUE(combined.exists);
		EXPECT_EQ(combined.resource.klass, rhi::native_slot_class::eShaderResource);
		EXPECT_EQ(combined.resource.index, 3u) << "the array before it took t0 through t2";
	}

	TEST(BindingAbi, ACombinedBindingTakesBothATextureAndASamplerSlot)
	{
		const ::fixture fixture;

		const rhi::native_binding combined = rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), 0, 3);
		ASSERT_TRUE(combined.exists);
		ASSERT_TRUE(combined.hasSampler);
		EXPECT_EQ(combined.sampler.klass, rhi::native_slot_class::eSampler);
		EXPECT_EQ(combined.sampler.index, 1u) << "set 0 binding 2 is a plain sampler and took s0";
	}

	TEST(BindingAbi, ABindlessBindingTakesASpaceOfItsOwnAtRegisterZero)
	{
		const ::fixture fixture;

		const rhi::native_binding bindless = rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eUnbounded, fixture.layout(), 1, 2);
		ASSERT_TRUE(bindless.exists);
		EXPECT_GT(bindless.resource.space, rhi::d3d12_register_space_for_set(1)) << "a bindless array takes a space above every set";
		EXPECT_EQ(bindless.resource.index, 0u);
		EXPECT_EQ(bindless.resource.klass, rhi::native_slot_class::eShaderResource);
	}

	TEST(BindingAbi, MetalNumbersItsArgumentTablesByBindingNumberBelowArgumentBuffers)
	{
		const ::fixture fixture;

		const rhi::native_binding uniform = rhi::native_binding_for(rhi::metal_api::Id, rhi::binding_tier::eDynamicIndexing, fixture.layout(), 0, 0);
		ASSERT_TRUE(uniform.exists);
		EXPECT_EQ(uniform.resource.klass, rhi::native_slot_class::eBuffer);
		EXPECT_EQ(uniform.resource.index, 0u);

		const rhi::native_binding texture = rhi::native_binding_for(rhi::metal_api::Id, rhi::binding_tier::eDynamicIndexing, fixture.layout(), 0, 1);
		ASSERT_TRUE(texture.exists);
		EXPECT_EQ(texture.resource.klass, rhi::native_slot_class::eTexture);
		EXPECT_EQ(texture.resource.index, 1u) << "the table index is the binding number, not a per-table counter";
	}

	TEST(BindingAbi, MetalHasNoAnswerForASecondSetBelowArgumentBuffers)
	{
		const ::fixture fixture;

		const rhi::native_binding second = rhi::native_binding_for(rhi::metal_api::Id, rhi::binding_tier::eDynamicIndexing, fixture.layout(), 1, 0);
		EXPECT_FALSE(second.exists);
	}

	TEST(BindingAbi, MetalAddressesASetAsAnArgumentBufferWhereItHasThem)
	{
		const ::fixture fixture;

		const rhi::native_binding uniform = rhi::native_binding_for(rhi::metal_api::Id, rhi::binding_tier::eUnbounded, fixture.layout(), 0, 0);
		ASSERT_TRUE(uniform.exists);
		EXPECT_EQ(uniform.resource.klass, rhi::native_slot_class::eArgumentBufferMember);
		EXPECT_EQ(uniform.resource.space, rhi::metal_argument_buffer_index_for_set(0));
		EXPECT_EQ(uniform.resource.index, 0u);

		const rhi::native_binding texture = rhi::native_binding_for(rhi::metal_api::Id, rhi::binding_tier::eUnbounded, fixture.layout(), 0, 1);
		ASSERT_TRUE(texture.exists);
		EXPECT_EQ(texture.resource.space, rhi::metal_argument_buffer_index_for_set(0)) << "every member of one set sits in that set's own buffer";
		EXPECT_EQ(texture.resource.index, 1u) << "the member's place in the struct, which is declaration order";

		const rhi::native_binding second = rhi::native_binding_for(rhi::metal_api::Id, rhi::binding_tier::eUnbounded, fixture.layout(), 1, 0);
		ASSERT_TRUE(second.exists) << "a set beyond the first has an answer once the device has argument buffers";
		EXPECT_EQ(second.resource.space, rhi::metal_argument_buffer_index_for_set(1));
		EXPECT_EQ(second.resource.index, 0u) << "members are numbered inside their own set, not across sets";
	}

	TEST(BindingAbi, BothHalvesOfACombinedBindingAreMembersOfTheSetsOwnArgumentBuffer)
	{
		const ::fixture fixture;

		const rhi::native_binding combined = rhi::native_binding_for(rhi::metal_api::Id, rhi::binding_tier::eUnbounded, fixture.layout(), 0, 3);
		ASSERT_TRUE(combined.exists);
		ASSERT_TRUE(combined.hasSampler);

		EXPECT_EQ(combined.resource.space, rhi::metal_argument_buffer_index_for_set(0));
		EXPECT_EQ(combined.resource.index, 5u) << "binding 0 took one member, the array at binding 1 took three, the sampler at binding 2 took one";

		EXPECT_EQ(combined.sampler.klass, rhi::native_slot_class::eArgumentBufferMember);
		EXPECT_EQ(combined.sampler.space, combined.resource.space) << "the sampler half is a member of the same buffer as its texture half, not of buffer 0";
		EXPECT_NE(combined.sampler.space, rhi::MetalPushConstantBufferIndex) << "a descriptor must not resolve into the reserved push constant buffer";
		EXPECT_EQ(combined.sampler.index, 6u) << "the texture half took the member above it";
	}

	TEST(BindingAbi, ABindingTheLayoutDoesNotDeclareHasNoSlot)
	{
		const ::fixture fixture;

		EXPECT_FALSE(rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), 0, 99).exists);
		EXPECT_FALSE(rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), 7, 0).exists);
		EXPECT_FALSE(rhi::native_binding_for(rhi::null_api::Id, rhi::binding_tier::eBasic, fixture.layout(), 0, 0).exists)
			<< "the Null backend has no native slots to speak for";
	}

	TEST(BindingAbi, AMapThatMatchesTheAbiIsAccepted)
	{
		const ::fixture fixture;

		for (const rhi::graphics_api_id api : { rhi::vulkan_api::Id, rhi::d3d12_api::Id, rhi::metal_api::Id })
		{
			azo::array<rhi::shader_binding_entry, 7> entries{};
			std::size_t count = 0;
			for (std::uint32_t set = 0; set < 2; ++set)
			{
				for (std::uint32_t binding = 0; binding < 4; ++binding)
				{
					const rhi::native_binding at = rhi::native_binding_for(api, rhi::binding_tier::eBasic, fixture.layout(), set, binding);
					if (!at.exists)
					{
						continue;
					}

					entries.at(count) = rhi::shader_binding_entry{
						.set		= set,
						.binding	= binding,
						.resource	= at.resource,
						.sampler	= at.sampler,
						.hasSampler = at.hasSampler,
					};
					++count;
				}
			}

			ASSERT_GT(count, 0u);

			const rhi::shader_binding_map map{ .bindings = std::span(entries).first(count) };
			EXPECT_FALSE(rhi::check_shader_binding_map(api, rhi::binding_tier::eBasic, fixture.layout(), map).found)
				<< "a map stating exactly what the ABI says was refused";
		}
	}

	TEST(BindingAbi, AnEmptyMapIsCheckedForItsRevisionAlone)
	{
		const ::fixture fixture;

		const rhi::shader_binding_map conforming{ .abi = rhi::ShaderAbiVersion };
		EXPECT_FALSE(rhi::check_shader_binding_map(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), conforming).found);

		const rhi::shader_binding_map stale{ .abi = rhi::shader_abi_version{ rhi::ShaderAbiVersion.value - 1 } };
		const rhi::shader_binding_disagreement bad = rhi::check_shader_binding_map(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), stale);
		EXPECT_TRUE(bad.found);
		EXPECT_TRUE(bad.wrongAbiVersion);
	}

	TEST(BindingAbi, AMapThatMovedASlotIsRefusedAndSaysWhere)
	{
		const ::fixture fixture;

		const rhi::native_binding at = rhi::native_binding_for(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), 1, 1);
		ASSERT_TRUE(at.exists);

		rhi::native_slot moved = at.resource;
		moved.space += 1;

		const azo::array entries
		{
			rhi::shader_binding_entry{
				.set	  = 1,
				.binding  = 1,
				.resource = moved,
			},
		};
		const rhi::shader_binding_map map{ .bindings = entries };

		const rhi::shader_binding_disagreement bad = rhi::check_shader_binding_map(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), map);
		ASSERT_TRUE(bad.found);
		EXPECT_FALSE(bad.wrongAbiVersion);
		EXPECT_FALSE(bad.unknownToLayout);
		EXPECT_EQ(bad.set, 1u);
		EXPECT_EQ(bad.binding, 1u);
		EXPECT_EQ(bad.declared, moved);
		EXPECT_EQ(bad.expected, at.resource) << "the refusal has to name where the binding actually lands, not only that it disagreed";
	}

	TEST(BindingAbi, AMapNamingABindingTheLayoutLacksIsRefusedAsThat)
	{
		const ::fixture fixture;

		const azo::array entries
		{
			rhi::shader_binding_entry{
				.set	 = 0,
				.binding = 9,
				.resource =
					rhi::native_slot{
						.space = 1,
						.index = 0,
					},
			},
		};
		const rhi::shader_binding_map map{ .bindings = entries };

		const rhi::shader_binding_disagreement bad = rhi::check_shader_binding_map(rhi::d3d12_api::Id, rhi::binding_tier::eBasic, fixture.layout(), map);
		ASSERT_TRUE(bad.found);
		EXPECT_TRUE(bad.unknownToLayout);
		EXPECT_EQ(bad.binding, 9u);
	}

	TEST(BindingAbi, TheAbiRevisionIsStated)
	{
		static_assert(rhi::ShaderAbiVersion.value >= 2);
		EXPECT_EQ(rhi::ShaderAbiVersion, rhi::shader_abi_version{ 2 });
	}

} // namespace
