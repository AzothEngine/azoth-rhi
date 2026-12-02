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
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"
#include "shaders/sampler_lod_bias_shaders.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint> // NOLINT
#include <cstring>
#include <limits>
#include <span>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class sampler_lod_bias_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(sampler_lod_bias_test);

	[[nodiscard]] rhi::sampler_desc biased_sampler(const float bias) AZO_NOEXCEPT
	{
		rhi::sampler_desc desc = test::samples::linear_sampler();
		desc.mipLodBias		   = bias;

		return desc;
	}

	TEST_P(sampler_lod_bias_test, ASamplerWithNoBiasIsCreatedWhetherOrNotBiasIsSupported)
	{
		const rhi::result<rhi::sampler_handle> sampler = dev().create_sampler_with_result(biased_sampler(0.0f));
		ASSERT_TRUE(test::ok(sampler));
		AZO_DISCARD(dev().destroy(sampler.value()));
	}

	TEST_P(sampler_lod_bias_test, ANonZeroBiasIsCreatedExactlyWhenTheCapsReportItAndRefusedOtherwise)
	{
		for (const float bias : azo::array{ -1.0f, 1.0f })
		{
			const rhi::result<rhi::sampler_handle> sampler = dev().create_sampler_with_result(biased_sampler(bias));
			if (caps().supportsSamplerLodBias)
			{
				EXPECT_TRUE(test::ok(sampler)) << "bias " << bias << " was refused on a device that reports supportsSamplerLodBias";
			}
			else
			{
				EXPECT_TRUE(test::failed(sampler, rhi::error_code::eUnsupportedFeature))
					<< "bias " << bias << " on a device that reports no supportsSamplerLodBias would be ignored or invalid, so it has to be refused";
			}

			if (sampler.has_value())
			{
				AZO_DISCARD(dev().destroy(sampler.value()));
			}
		}
	}

	TEST_P(sampler_lod_bias_test, ReportsARangeAroundZeroExactlyWhenItReportsBiasSupport)
	{
		if (caps().supportsSamplerLodBias)
		{
			EXPECT_LT(caps().minSamplerLodBias, 0.0f) << "a device that applies a bias has to report how far below zero one may go";
			EXPECT_GT(caps().maxSamplerLodBias, 0.0f) << "a device that applies a bias has to report how far above zero one may go";
		}
		else
		{
			EXPECT_EQ(caps().minSamplerLodBias, 0.0f) << "a device that applies no bias reported a lower limit for one";
			EXPECT_EQ(caps().maxSamplerLodBias, 0.0f) << "a device that applies no bias reported an upper limit for one";
		}
	}

	TEST_P(sampler_lod_bias_test, ABiasAtEitherEndOfTheRangeIsCreatedAndOnePastItIsRefused)
	{
		if (!caps().supportsSamplerLodBias)
		{
			for (const float bias : azo::array{ 100.0f, std::numeric_limits<float>::quiet_NaN() })
			{
				EXPECT_TRUE(test::failed(dev().create_sampler_with_result(biased_sampler(bias)), rhi::error_code::eUnsupportedFeature))
					<< "bias " << bias << " on a device that applies none has to be refused as unsupported, whatever its size";
			}

			return;
		}

		const float lowest	= caps().minSamplerLodBias;
		const float highest = caps().maxSamplerLodBias;
		for (const float bias : azo::array{ lowest, highest })
		{
			const rhi::result<rhi::sampler_handle> sampler = dev().create_sampler_with_result(biased_sampler(bias));
			EXPECT_TRUE(test::ok(sampler)) << "bias " << bias << " is within " << lowest << " to " << highest << " and was refused";
			if (sampler.has_value())
			{
				AZO_DISCARD(dev().destroy(sampler.value()));
			}
		}

		constexpr float infinity = std::numeric_limits<float>::infinity();
		for (const float bias : azo::array{ std::nextafter(lowest, -infinity), std::nextafter(highest, infinity), std::numeric_limits<float>::quiet_NaN() })
		{
			const rhi::result<rhi::sampler_handle> sampler = dev().create_sampler_with_result(biased_sampler(bias));
			EXPECT_TRUE(test::failed(sampler, rhi::error_code::eInvalidArgument))
				<< "bias " << bias << " is outside " << lowest << " to " << highest << " and was taken";
			if (sampler.has_value())
			{
				AZO_DISCARD(dev().destroy(sampler.value()));
			}
		}
	}

	constexpr std::uint32_t LevelsDim	  = 256;
	constexpr std::uint32_t LevelCount	  = 9;
	constexpr std::uint32_t TargetDim	  = 64;
	constexpr std::uint64_t TexelBytes	  = sizeof(float);
	constexpr std::uint64_t CopyAlignment = 256;
	constexpr std::uint64_t TargetBytes	  = std::uint64_t{ TargetDim } * TargetDim * TexelBytes;

	// The unbiased mip level is log2(LevelsDim / TargetDim).
	constexpr azo::array ShiftBiases{ 0.0f, -1.0f, 1.0f };
	constexpr azo::array ShiftedLevels{ 2.0f, 1.0f, 3.0f };
	constexpr azo::array Unbiased{ 0.0f };
	constexpr float NothingDrawn = -1.0f;

	constexpr std::size_t MaxDraws = ShiftBiases.size();

	[[nodiscard]] constexpr std::uint32_t level_dim(const std::uint32_t level) AZO_NOEXCEPT
	{
		return std::max(LevelsDim >> level, 1u);
	}

	[[nodiscard]] constexpr std::uint64_t level_offset(const std::uint32_t level) AZO_NOEXCEPT
	{
		std::uint64_t offset = 0;
		for (std::uint32_t below = 0; below < level; ++below)
		{
			const std::uint64_t bytes = std::uint64_t{ level_dim(below) } * level_dim(below) * TexelBytes;
			offset += (bytes + CopyAlignment - 1) / CopyAlignment * CopyAlignment;
		}

		return offset;
	}

	struct level_probe final
	{
		rhi::device device;
		rhi::texture_handle levels{};
		rhi::texture_view_handle levelsView{};
		rhi::buffer_handle upload{};
		rhi::buffer_handle readback{};
		rhi::timeline_handle done{};
		rhi::descriptor_set_layout_handle setLayout{};
		rhi::pipeline_layout_handle layout{};
		rhi::graphics_pipeline_handle pipeline{};
		azo::array<rhi::texture_handle, MaxDraws> targets{};
		azo::array<rhi::texture_view_handle, MaxDraws> targetViews{};
		azo::array<rhi::sampler_handle, MaxDraws> samplers{};
		std::size_t draws = 0;

		explicit level_probe(const rhi::device owner) AZO_NOEXCEPT : device(owner) {}

		level_probe(const level_probe &)			 = delete;
		level_probe & operator=(const level_probe &) = delete;
		level_probe(level_probe &&)					 = delete;
		level_probe & operator=(level_probe &&)		 = delete;

		~level_probe()
		{
			const auto release = [this](const auto handle)
			{
				if (handle.is_valid())
				{
					AZO_DISCARD(device.destroy(handle));
				}
			};

			release(pipeline);
			release(layout);
			release(setLayout);
			for (std::size_t draw = 0; draw < MaxDraws; ++draw)
			{
				release(samplers.at(draw));
				release(targetViews.at(draw));
				release(targets.at(draw));
			}

			release(done);
			release(readback);
			release(upload);
			release(levelsView);
			release(levels);
		}
	};

	[[nodiscard]] rhi::sampler_desc nearest_sampler(const float bias) AZO_NOEXCEPT
	{
		rhi::sampler_desc desc = biased_sampler(bias);
		desc.magFilter		   = rhi::filter::eNearest;
		desc.minFilter		   = rhi::filter::eNearest;
		desc.mipmapMode		   = rhi::mipmap_mode::eNearest;
		desc.addressU		   = rhi::address_mode::eClampToEdge;
		desc.addressV		   = rhi::address_mode::eClampToEdge;
		desc.addressW		   = rhi::address_mode::eClampToEdge;

		return desc;
	}

	[[nodiscard]] bool has_level_shaders(const rhi::graphics_api_id api) AZO_NOEXCEPT
	{
		return api == rhi::vulkan_api::Id || api == rhi::d3d12_api::Id || api == rhi::metal_api::Id || api == rhi::metal4_api::Id;
	}

	[[nodiscard]] azo::array<rhi::shader_binary, 2> level_shaders(const rhi::graphics_api_id api) AZO_NOEXCEPT
	{
		rhi::shader_binary vertex
		{
			.stage		= rhi::shader_stage::eVertex,
			.entryPoint = "vertexMain",
		};
		if (api == rhi::vulkan_api::Id)
		{
			vertex.format = rhi::shader_binary_format::eSpirV;
			vertex.data	  = test::shaders::SamplerLodBiasSpirv.data();
			vertex.size	  = test::shaders::SamplerLodBiasSpirv.size() * sizeof(std::uint32_t);
		}
		else if (api == rhi::d3d12_api::Id)
		{
			vertex.format = rhi::shader_binary_format::eDxil;
			vertex.data	  = test::shaders::SamplerLodBiasVertexDxil.data();
			vertex.size	  = test::shaders::SamplerLodBiasVertexDxil.size();
		}
		else
		{
			vertex.format	= rhi::shader_binary_format::eBackendNative;
			vertex.isSource = true;
			vertex.data		= test::shaders::SamplerLodBiasMsl.data();
			vertex.size		= test::shaders::SamplerLodBiasMsl.size();
		}

		rhi::shader_binary fragment = vertex;
		fragment.stage				= rhi::shader_stage::eFragment;
		fragment.entryPoint			= "fragmentMain";
		if (api == rhi::d3d12_api::Id)
		{
			fragment.data = test::shaders::SamplerLodBiasFragmentDxil.data();
			fragment.size = test::shaders::SamplerLodBiasFragmentDxil.size();
		}

		return { vertex, fragment };
	}

	[[nodiscard]] bool fill_levels(rhi::device device, const rhi::buffer_handle upload, rhi::error & error)
	{
		const rhi::mapped_memory staging = device.map(upload, rhi::map_desc{ .mode = rhi::map_mode::eWrite }, error);
		if (staging.data == nullptr)
		{
			return false;
		}

		const std::span<std::byte> bytes(static_cast<std::byte *>(staging.data), staging.size);
		for (std::uint32_t level = 0; level < LevelCount; ++level)
		{
			const azo::vector<float> texels(std::size_t{ level_dim(level) } * level_dim(level), static_cast<float>(level));
			std::memcpy(bytes.subspan(level_offset(level), texels.size() * sizeof(float)).data(), texels.data(), texels.size() * sizeof(float));
		}

		if (!staging.coherent && !device.flush_mapped_range(upload, 0, level_offset(LevelCount), error))
		{
			return false;
		}

		return device.unmap(upload, error);
	}

	[[nodiscard]] bool build(
		level_probe & probe, const rhi::graphics_api_id api, const std::span<const float> biases, const std::uint32_t blendAttachments, rhi::error & error)
	{
		rhi::texture_desc levelsDesc = test::samples::mipped_texture_2d(LevelsDim, LevelCount);
		levelsDesc.format			 = rhi::format::eR32Float;

		probe.levels = probe.device.create_texture(levelsDesc, error);
		if (!probe.levels.is_valid())
		{
			return false;
		}

		rhi::texture_view_desc levelsViewDesc = test::samples::full_texture_view();
		levelsViewDesc.range.mipCount		  = LevelCount;

		probe.levelsView = probe.device.create_texture_view(probe.levels, levelsViewDesc, error);
		probe.upload	 = probe.device.create_buffer(test::samples::upload_buffer(level_offset(LevelCount)), error);
		probe.readback	 = probe.device.create_buffer(test::samples::readback_buffer(TargetBytes * MaxDraws), error);
		probe.done		 = probe.device.create_timeline(test::samples::timeline(), error);
		if (!probe.levelsView.is_valid() || !probe.upload.is_valid() || !probe.readback.is_valid() || !probe.done.is_valid())
		{
			return false;
		}

		for (const float bias : biases.first(std::min(biases.size(), MaxDraws)))
		{
			const std::size_t draw = probe.draws;
			probe.targets.at(draw) = probe.device.create_texture(test::samples::color_target_2d(TargetDim, rhi::format::eR32Float), error);
			if (!probe.targets.at(draw).is_valid())
			{
				return false;
			}

			probe.targetViews.at(draw) = probe.device.create_texture_view(probe.targets.at(draw), test::samples::full_texture_view(), error);
			probe.samplers.at(draw)	   = probe.device.create_sampler(nearest_sampler(bias), error);
			if (!probe.targetViews.at(draw).is_valid() || !probe.samplers.at(draw).is_valid())
			{
				return false;
			}

			++probe.draws;
		}

		const azo::array bindings
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eTextureSRV,
			},
			rhi::descriptor_binding{
				.binding = 1,
				.type	 = rhi::descriptor_type::eSampler,
			},
		};
		probe.setLayout = probe.device.create_descriptor_set_layout(
			rhi::descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "azoth.rhi.test.levelSet",
			},
			error);
		if (!probe.setLayout.is_valid())
		{
			return false;
		}

		const azo::array sets{ probe.setLayout };
		probe.layout = probe.device.create_pipeline_layout(
			rhi::pipeline_layout_desc{
				.sets	   = sets,
				.debugName = "azoth.rhi.test.levelLayout",
			},
			error);
		if (!probe.layout.is_valid())
		{
			return false;
		}

		const azo::array shaders = level_shaders(api);
		const rhi::vertex_input_desc vertexInput{};

		rhi::graphics_pipeline_desc desc{};
		desc.layout							 = probe.layout;
		desc.shaders						 = shaders;
		desc.vertexInput					 = &vertexInput;
		desc.raster.cullMode				 = rhi::cull_mode::eNone;
		desc.renderTarget.colorFormats.at(0) = rhi::format::eR32Float;
		desc.renderTarget.colorFormatCount	 = 1;
		desc.blend.attachmentCount			 = blendAttachments;
		desc.debugName						 = "azoth.rhi.test.levelDraw";

		probe.pipeline = probe.device.create_graphics_pipeline(desc, error);

		return probe.pipeline.is_valid() && fill_levels(probe.device, probe.upload, error);
	}

	[[nodiscard]] azo::vector<rhi::buffer_texture_copy> every_level()
	{
		azo::vector<rhi::buffer_texture_copy> regions;
		regions.reserve(LevelCount);
		for (std::uint32_t level = 0; level < LevelCount; ++level)
		{
			regions.push_back(rhi::buffer_texture_copy{
				.bufferOffset  = level_offset(level),
				.subresource   = { .mip = level },
				.textureExtent = {
					.width	= level_dim(level),
					.height = level_dim(level),
				},
			});
		}

		return regions;
	}

	[[nodiscard]] testing::AssertionResult run_and_wait(test::recording & recording, rhi::device device, const rhi::timeline_handle done)
	{
		rhi::error error{};

		if (!recording.end())
		{
			return testing::AssertionFailure() << "the recording did not close: " << test::describe(recording.get_error());
		}

		rhi::queue queue = device.get_queue(rhi::queue_type::eGraphics);
		azo::array<const rhi::command_list *, 1> lists{ &recording.list() };
		const azo::array signals
		{
			rhi::timeline_point{
				.timeline = done,
				.value	  = 1,
			},
		};
		if (!queue.submit(
				{
					.commandLists = lists,
					.signals	  = signals,
					.debugName	  = "samplerLodBias",
				},
				error))
		{
			return testing::AssertionFailure() << "the submit was refused: " << test::describe(error);
		}

		if (!queue.wait(done, 1, test::WaitTimeoutNanoseconds, error))
		{
			return testing::AssertionFailure() << "the draws never completed: " << test::describe(error);
		}

		return testing::AssertionSuccess();
	}

	[[nodiscard]] azo::vector<float> center_texels(level_probe & probe, rhi::error & error)
	{
		const rhi::mapped_memory mapped = probe.device.map(probe.readback, rhi::map_desc{ .mode = rhi::map_mode::eRead }, error);
		if (mapped.data == nullptr)
		{
			return {};
		}

		if (!mapped.coherent && !probe.device.invalidate_mapped_range(probe.readback, 0, TargetBytes * probe.draws, error))
		{
			return {};
		}

		constexpr std::uint64_t center = ((std::uint64_t{ TargetDim / 2 } * TargetDim) + (TargetDim / 2)) * TexelBytes;

		azo::vector<float> centers(probe.draws, NothingDrawn);
		const std::span<const std::byte> base(static_cast<const std::byte *>(mapped.data), mapped.size);
		for (std::size_t draw = 0; draw < probe.draws; ++draw)
		{
			std::memcpy(&centers.at(draw), base.subspan((draw * TargetBytes) + center, sizeof(float)).data(), sizeof(float));
		}

		AZO_DISCARD(probe.device.unmap(probe.readback, error));

		return centers;
	}

	void draw_each_sampler(level_probe & probe, azo::vector<float> & centers)
	{
		rhi::device device = probe.device;
		rhi::error error{};

		rhi::descriptor_arena arena = device.create_descriptor_arena(test::samples::descriptor_arena(), error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));

		azo::array<rhi::descriptor_set_handle, MaxDraws> sets{};
		for (std::size_t draw = 0; draw < probe.draws; ++draw)
		{
			sets.at(draw) = arena.allocate(rhi::descriptor_set_alloc_desc{ .layout = probe.setLayout }, error);
			ASSERT_TRUE(test::ok(sets.at(draw).is_valid(), error));

			const azo::array texture
			{
				rhi::descriptor_write_texture{
					.set	 = sets.at(draw),
					.binding = 0,
					.type	 = rhi::descriptor_type::eTextureSRV,
					.view	 = probe.levelsView,
				},
			};

			const azo::array sampler
			{
				rhi::descriptor_write_sampler{
					.set	 = sets.at(draw),
					.binding = 1,
					.sampler = probe.samplers.at(draw),
				},
			};
			ASSERT_TRUE(test::ok(device.update_descriptors(texture, error), error));
			ASSERT_TRUE(test::ok(device.update_descriptors(sampler, error), error));
		}

		{
			test::recording recording(device);
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			rhi::command_list & list = recording.list();

			const rhi::texture_subresource_range allLevels
			{
				.baseMip  = 0,
				.mipCount = LevelCount,
			};
			const azo::array toCopyDst
			{
				rhi::texture_barrier{
					.texture = probe.levels,
					.before	 = { .use = rhi::resource_use::eDiscard },
					.after	 = {
						.use	= rhi::resource_use::eCopyDst,
						.stages = rhi::stage::eCopy,
					},
					.range = allLevels,
				},
			};
			ASSERT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = toCopyDst }, error), error));

			const azo::vector regions = every_level();
			ASSERT_TRUE(test::ok(list.copy_buffer_to_texture(probe.levels, probe.upload, regions, error), error));

			azo::vector<rhi::texture_barrier> toDraw
			{
				rhi::texture_barrier{
					.texture = probe.levels,
					.before	 = {
						.use	= rhi::resource_use::eCopyDst,
						.stages = rhi::stage::eCopy,
					},
					.after = {
						.use	= rhi::resource_use::eSampledRead,
						.stages = rhi::stage::eFragmentShading,
					},
					.range = allLevels,
				},
			};
			for (std::size_t draw = 0; draw < probe.draws; ++draw)
			{
				toDraw.push_back(rhi::texture_barrier{
					.texture = probe.targets.at(draw),
					.before	 = { .use = rhi::resource_use::eDiscard },
					.after	 = {
						.use	= rhi::resource_use::eColorTarget,
						.stages = rhi::stage::eColorOutput,
					},
					.range = test::samples::whole_color_range(),
				});
			}

			ASSERT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = toDraw }, error), error));

			for (std::size_t draw = 0; draw < probe.draws; ++draw)
			{
				const azo::array colors
				{
					rhi::rendering_attachment{
						.view  = probe.targetViews.at(draw),
						.state = {
							.use	= rhi::resource_use::eColorTarget,
							.stages = rhi::stage::eColorOutput,
						},
						.load		= rhi::load_op::eClear,
						.store		= rhi::store_op::eStore,
						.clearColor = { .r = NothingDrawn },
					},
				};
				ASSERT_TRUE(test::ok(list.begin_rendering(
										 rhi::begin_rendering_desc{
											 .colors = colors,
											 .width	 = TargetDim,
											 .height = TargetDim,
										 },
										 error),
					error));
				ASSERT_TRUE(test::ok(list.set_graphics_pipeline(probe.pipeline, error), error));
				ASSERT_TRUE(test::ok(list.bind_descriptor_set(probe.layout, 0, sets.at(draw), {}, error), error));
				ASSERT_TRUE(test::ok(list.set_viewport(
										 rhi::viewport{
											 .width	 = TargetDim,
											 .height = TargetDim,
										 },
										 error),
					error));
				ASSERT_TRUE(test::ok(list.set_scissor(
										 rhi::rect_2d{
											 .width	 = TargetDim,
											 .height = TargetDim,
										 },
										 error),
					error));
				ASSERT_TRUE(test::ok(list.draw(3, 1, 0, 0, error), error));
				ASSERT_TRUE(test::ok(list.end_rendering(error), error));
			}

			azo::vector<rhi::texture_barrier> toCopySrc;
			toCopySrc.reserve(probe.draws);
			for (std::size_t draw = 0; draw < probe.draws; ++draw)
			{
				toCopySrc.push_back(rhi::texture_barrier{
					.texture = probe.targets.at(draw),
					.before	 = {
						.use	= rhi::resource_use::eColorTarget,
						.stages = rhi::stage::eColorOutput,
					},
					.after = {
						.use	= rhi::resource_use::eCopySrc,
						.stages = rhi::stage::eCopy,
					},
					.range = test::samples::whole_color_range(),
				});
			}

			ASSERT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .textures = toCopySrc }, error), error));

			for (std::size_t draw = 0; draw < probe.draws; ++draw)
			{
				const azo::array region
				{
					rhi::buffer_texture_copy{
						.bufferOffset  = draw * TargetBytes,
						.subresource   = { .mip = 0 },
						.textureExtent = {
							.width	= TargetDim,
							.height = TargetDim,
						},
					},
				};
				ASSERT_TRUE(test::ok(list.copy_texture_to_buffer(probe.readback, probe.targets.at(draw), region, error), error));
			}

			ASSERT_TRUE(run_and_wait(recording, device, probe.done));
		}

		centers = center_texels(probe, error);
		ASSERT_EQ(centers.size(), probe.draws) << "the readback buffer could not be mapped, so nothing was checked: " << test::describe(error);
	}

	TEST_P(sampler_lod_bias_test, AReportedBiasMovesTheSampledLevelByExactlyTheBias)
	{
		if (!caps().supportsSamplerLodBias)
		{
			GTEST_SKIP() << "this device reports no sampler LOD bias, so there is no shift to measure";
		}

		if (is_null_backend())
		{
			GTEST_SKIP() << "the Null backend draws nothing, so no level is ever sampled";
		}

		if (!has_level_shaders(caps().apiId))
		{
			GTEST_SKIP() << "the probe carries SPIR-V, DXIL and MSL only, so it has no shader for this backend";
		}

		rhi::error error{};
		level_probe probe(dev());
		ASSERT_TRUE(test::ok(build(probe, caps().apiId, ShiftBiases, 1, error), error)) << "the level probe could not be built";

		azo::vector<float> sampled;
		ASSERT_NO_FATAL_FAILURE(draw_each_sampler(probe, sampled));

		ASSERT_NE(sampled.at(0), NothingDrawn) << "the draw with no bias left the clear value at the center, so nothing was rasterized there";
		ASSERT_EQ(sampled.at(0), ShiftedLevels.at(0)) << "with no bias the draw read level " << sampled.at(0)
													  << ", where its footprint puts level 2, so the probe is wrong before any bias is applied";
		for (std::size_t shift = 1; shift < ShiftBiases.size(); ++shift)
		{
			EXPECT_EQ(sampled.at(shift), ShiftedLevels.at(shift))
				<< "bias " << ShiftBiases.at(shift) << " read level " << sampled.at(shift) << " instead of level " << ShiftedLevels.at(shift)
				<< ", so a bias this device reports as supported was not applied";
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "the biased draws reported errors to the native validation layer");
	}

	TEST_P(sampler_lod_bias_test, AColorTargetGivenNoBlendStateIsWrittenWithTheDefaultOne)
	{
		if (is_null_backend())
		{
			GTEST_SKIP() << "the Null backend draws nothing, so no write can be observed";
		}

		if (!has_level_shaders(caps().apiId))
		{
			GTEST_SKIP() << "the probe carries SPIR-V, DXIL and MSL only, so it has no shader for this backend";
		}

		rhi::error error{};
		level_probe probe(dev());
		ASSERT_TRUE(test::ok(build(probe, caps().apiId, Unbiased, 0, error), error)) << "the level probe could not be built";

		azo::vector<float> written;
		ASSERT_NO_FATAL_FAILURE(draw_each_sampler(probe, written));

		EXPECT_EQ(written.at(0), ShiftedLevels.at(0)) << "a pipeline with one color target and blend.attachmentCount 0 left " << written.at(0)
													  << " at the center, where the default blend state writes the sampled level 2";

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a pipeline left to the default blend state reported errors to the native validation layer");
	}

} // namespace
