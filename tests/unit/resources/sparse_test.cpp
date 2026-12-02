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

#include "azoth/base/pp/discard.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <string_view>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class sparse_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(sparse_test);

	constexpr std::uint64_t PageBytes = std::uint64_t{ 64 } * 1024;

	[[nodiscard]] rhi::buffer_desc sparse_buffer()
	{
		rhi::buffer_desc desc{};
		desc.size				= PageBytes * 4;
		desc.usage				= rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage) | rhi::buffer_usage::eCopyDst;
		desc.memory				= rhi::memory_usage::eGpuOnly;
		desc.allowSparseBinding = true;
		desc.debugName			= "azoth.rhi.test.sparseBuffer";

		return desc;
	}

	TEST_P(sparse_test, BindsAPageIntoASparseBufferAndTakesItBackOut)
	{
		AZO_RHI_REQUIRE_CAP(caps().sparseTier >= rhi::sparse_tier::eBuffers, "sparse buffers");

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(sparse_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error)) << "a device reporting sparse buffers refused to create one";

		const rhi::heap_handle heap = dev().create_heap(test::samples::gpu_heap(PageBytes * 4), error);
		ASSERT_TRUE(test::ok(heap.is_valid(), error));

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const azo::array bind
		{
			rhi::sparse_buffer_bind{
				.buffer			= buffer,
				.resourceOffset = 0,
				.page =
					rhi::sparse_memory_page{
						.heap		= heap,
						.heapOffset = 0,
						.size		= PageBytes,
					},
			},
		};

		rhi::sparse_bind_desc bound{};
		bound.buffers	= bind;
		bound.debugName = "azoth.rhi.test.bindPage";
		EXPECT_TRUE(test::ok(queue.bind_sparse(bound, error), error)) << "binding one page to a sparse buffer failed";

		const azo::array unbind
		{
			rhi::sparse_buffer_bind{
				.buffer			= buffer,
				.resourceOffset = 0,
				.page			= rhi::sparse_memory_page{ .size = PageBytes },
			},
		};

		rhi::sparse_bind_desc released{};
		released.buffers   = unbind;
		released.debugName = "azoth.rhi.test.unbindPage";
		EXPECT_TRUE(test::ok(queue.bind_sparse(released, error), error)) << "unbinding a page from a sparse buffer failed";

		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &error), error));
	}

	TEST_P(sparse_test, RefusesASparseBindAgainstABufferThatDidNotAskForOne)
	{
		AZO_RHI_REQUIRE_CAP(caps().sparseTier >= rhi::sparse_tier::eBuffers, "sparse buffers");

		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "a backend that remembers what a buffer was created as");

		rhi::error error{};
		const rhi::buffer_handle ordinary = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(ordinary.is_valid(), error));

		const rhi::heap_handle heap = dev().create_heap(test::samples::gpu_heap(PageBytes * 4), error);
		ASSERT_TRUE(test::ok(heap.is_valid(), error));

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const azo::array bind
		{
			rhi::sparse_buffer_bind{
				.buffer			= ordinary,
				.resourceOffset = 0,
				.page =
					rhi::sparse_memory_page{
						.heap		= heap,
						.heapOffset = 0,
						.size		= PageBytes,
					},
			},
		};

		rhi::sparse_bind_desc bound{};
		bound.buffers = bind;

		rhi::error bindError{};
		EXPECT_FALSE(queue.bind_sparse(bound, bindError)) << "a page was bound into a buffer that owns its memory outright";
		EXPECT_TRUE(test::error_is_populated(bindError));

		EXPECT_TRUE(test::ok(dev().destroy(ordinary, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &error), error));
	}

	TEST_P(sparse_test, ADeviceWithoutSparseRefusesToCreateASparseBuffer)
	{
		AZO_RHI_REQUIRE_CAP(caps().sparseTier == rhi::sparse_tier::eNone, "a device without sparse support");

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(sparse_buffer(), error);

		EXPECT_FALSE(buffer.is_valid()) << "a device reporting no sparse support created a sparse buffer anyway";
		EXPECT_TRUE(test::error_is_populated(error));
	}

	TEST_P(sparse_test, BindsATileIntoASparseTexture)
	{
		AZO_RHI_REQUIRE_CAP(caps().sparseTier >= rhi::sparse_tier::eResidentTextures, "sparse textures");

		rhi::error error{};
		rhi::texture_desc desc	= test::samples::sampled_texture_2d();
		desc.width				= 512;
		desc.height				= 512;
		desc.mipLevels			= 1;
		desc.allowSparseBinding = true;
		desc.debugName			= "azoth.rhi.test.sparseTexture";

		const rhi::texture_handle texture = dev().create_texture(desc, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error)) << "a device reporting sparse textures refused to create one";

		const rhi::heap_handle heap = dev().create_heap(test::samples::gpu_heap(PageBytes * 16), error);
		ASSERT_TRUE(test::ok(heap.is_valid(), error));

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const azo::array bind
		{
			rhi::sparse_texture_bind{
				.texture = texture,
				.subresource =
					rhi::texture_subresource{
						.aspects = rhi::texture_aspect::eColor,
						.mip	 = 0,
						.layer	 = 0,
					},
				.offset =
					rhi::offset_3d{
						.x = 0,
						.y = 0,
						.z = 0,
					},
				.extent =
					rhi::extent_3d{
						.width	= 128,
						.height = 128,
						.depth	= 1,
					},
				.page =
					rhi::sparse_memory_page{
						.heap		= heap,
						.heapOffset = 0,
						.size		= PageBytes,
					},
			},
		};

		rhi::sparse_bind_desc bound{};
		bound.textures	= bind;
		bound.debugName = "azoth.rhi.test.bindTile";
		EXPECT_TRUE(test::ok(queue.bind_sparse(bound, error), error)) << "binding one tile to a sparse texture failed";

		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &error), error));
	}

	// The facade refuses first without the tier so this calls the backend block directly.
	TEST_P(sparse_test, RefusesASparseTextureShapeTheBackendCanNeverMakeWhateverItsTier)
	{
		const bool vulkan = caps().apiId == rhi::vulkan_api::Id;
		AZO_RHI_REQUIRE_CAP(vulkan || caps().apiId == rhi::d3d12_api::Id, "the Vulkan or Direct3D 12 backend");

		void * const impl						= rhi::detail_rhi::facade_builder::impl_of(dev());
		const rhi::core_device_api * const core = rhi::detail_rhi::facade_builder::blocks_of(dev())->device().core;

		rhi::texture_desc line	= test::samples::sampled_texture_2d();
		line.type				= rhi::texture_type::eTex1D;
		line.height				= 1;
		line.allowSparseBinding = true;

		rhi::texture_desc sampled  = test::samples::color_target_2d();
		sampled.usage			   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eColorAttachment) | rhi::texture_usage::eSampled;
		sampled.samples			   = rhi::sample_count::e4;
		sampled.allowSparseBinding = true;

		struct shape
		{
			const rhi::texture_desc * desc;
			rhi::error_code code;
			std::string_view named;
			bool vulkanOnly;
		};

		const auto shapes = azo::to_array<shape>({
			{
				.desc		= &line,
				.code		= rhi::error_code::eInvalidArgument,
				.named		= "1D",
				.vulkanOnly = false,
			},
			{
				.desc		= &sampled,
				.code		= rhi::error_code::eUnsupportedFeature,
				.named		= "multisampled",
				.vulkanOnly = true,
			},
		});

		for (const auto & shape : shapes)
		{
			if (shape.vulkanOnly && !vulkan)
			{
				continue;
			}

			rhi::error error{};
			const rhi::texture_handle texture = core->createTexture(impl, *shape.desc, &error);
			EXPECT_TRUE(test::failed(texture.is_valid(), error, shape.code));
			EXPECT_TRUE(error.message != nullptr && std::string_view(error.message).contains(shape.named))
				<< "the refusal does not name the shape (" << shape.named << "): " << test::describe(error);
			if (texture.is_valid())
			{
				AZO_DISCARD(dev().destroy(texture, {}, &error));
			}
		}
	}

} // namespace
