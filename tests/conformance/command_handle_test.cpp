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
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "shaders/sampler_lod_bias_shaders.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <cstring>
#include <initializer_list>
#include <limits>
#include <memory>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	constexpr std::uint32_t NoOperand = std::numeric_limits<std::uint32_t>::max();

	constexpr const char * EmptyKernelMsl = R"MSL(
#include <metal_stdlib>
kernel void azothRhiTestNothing(uint index [[thread_position_in_grid]])
{
}
)MSL";

	// One compute entry point named main with a local size of one and an empty body.
	constexpr azo::array<std::uint32_t, 35> EmptyKernelSpirv
	{
		0x07230203u,
		0x00010000u,
		0u,
		5u,
		0u,
		0x00020011u,
		1u,
		0x0003000eu,
		0u,
		1u,
		0x0005000fu,
		5u,
		1u,
		0x6e69616du,
		0u,
		0x00060010u,
		1u,
		17u,
		1u,
		1u,
		1u,
		0x00020013u,
		2u,
		0x00030021u,
		3u,
		2u,
		0x00050036u,
		2u,
		1u,
		0u,
		3u,
		0x000200f8u,
		4u,
		0x000100fdu,
		0x00010038u,
	};

	[[nodiscard]] rhi::device_desc unvalidated() AZO_NOEXCEPT
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.validation		  = rhi::validation_mode::eOff;

		return desc;
	}

	[[nodiscard]] azo::array<rhi::shader_binary, 2> draw_shaders(const rhi::graphics_api_id api) AZO_NOEXCEPT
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

	[[nodiscard]] rhi::shader_binary empty_kernel(const bool takesSource) AZO_NOEXCEPT
	{
		rhi::shader_binary kernel
		{
			.stage			 = rhi::shader_stage::eCompute,
			.format			 = rhi::shader_binary_format::eSpirV,
			.data			 = EmptyKernelSpirv.data(),
			.size			 = EmptyKernelSpirv.size() * sizeof(std::uint32_t),
			.entryPoint		 = "main",
			.threadgroupSize = {
				.x = 1,
				.y = 1,
				.z = 1,
			},
		};
		if (takesSource)
		{
			kernel.format	  = rhi::shader_binary_format::eBackendNative;
			kernel.data		  = EmptyKernelMsl;
			kernel.size		  = std::strlen(EmptyKernelMsl);
			kernel.entryPoint = "azothRhiTestNothing";
			kernel.isSource	  = true;
		}

		return kernel;
	}

	class command_handle_test : public test::backend_test
	{
	protected:
		void SetUp() override
		{
			backend_test::SetUp();

			if (IsSkipped() || HasFatalFailure())
			{
				return;
			}

			m_ours	 = std::make_unique<test::device_harness>(current_backend(), unvalidated());
			m_theirs = std::make_unique<test::device_harness>(current_backend(), unvalidated());
			ASSERT_TRUE(test::ok(m_ours->is_valid(), m_ours->get_error()));
			ASSERT_TRUE(test::ok(m_theirs->is_valid(), m_theirs->get_error()));

			rhi::error error{};
			m_theirBuffer = m_theirs->get().create_buffer(test::samples::storage_buffer(), error);
			ASSERT_TRUE(test::ok(m_theirBuffer.is_valid(), error));
			m_buffer = ours().create_buffer(test::samples::storage_buffer(), error);
			ASSERT_TRUE(test::ok(m_buffer.is_valid(), error));
			m_target = ours().create_texture(test::samples::color_target_2d(), error);
			ASSERT_TRUE(test::ok(m_target.is_valid(), error));
			m_view = ours().create_texture_view(m_target, test::samples::full_texture_view(), error);
			ASSERT_TRUE(test::ok(m_view.is_valid(), error));

			if (our_caps().supportsTimestampQueries)
			{
				m_pool = ours().create_query_pool(test::samples::timestamp_pool(), error);
				ASSERT_TRUE(test::ok(m_pool.is_valid(), error));
			}

			if (our_caps().supportsRayTracing)
			{
				m_rayPipeline = ours().create_ray_tracing_pipeline(rhi::ray_tracing_pipeline_desc{}, error);
				ASSERT_TRUE(test::ok(m_rayPipeline.is_valid(), error));
				m_structure = ours().create_acceleration_structure(
					rhi::acceleration_structure_desc{
						.storage = m_buffer,
						.size	 = test::samples::BufferSize,
					},
					error);
				ASSERT_TRUE(test::ok(m_structure.is_valid(), error));
			}
		}

		void TearDown() override
		{
			if (m_structure.is_valid())
			{
				AZO_DISCARD(ours().destroy(m_structure));
			}

			if (m_rayPipeline.is_valid())
			{
				AZO_DISCARD(ours().destroy(m_rayPipeline));
			}

			if (m_pool.is_valid())
			{
				AZO_DISCARD(ours().destroy(m_pool));
			}

			if (m_view.is_valid())
			{
				AZO_DISCARD(ours().destroy(m_view));
			}

			if (m_target.is_valid())
			{
				AZO_DISCARD(ours().destroy(m_target));
			}

			if (m_buffer.is_valid())
			{
				AZO_DISCARD(ours().destroy(m_buffer));
			}

			if (m_theirBuffer.is_valid())
			{
				AZO_DISCARD(m_theirs->get().destroy(m_theirBuffer));
			}

			m_theirs.reset();
			m_ours.reset();
		}

		[[nodiscard]] rhi::device ours() const AZO_NOEXCEPT
		{
			return m_ours->get();
		}

		[[nodiscard]] const rhi::device_caps & our_caps() const AZO_NOEXCEPT
		{
			return m_ours->get().get_caps();
		}

		[[nodiscard]] bool is_metal() const AZO_NOEXCEPT
		{
			return our_caps().apiId == rhi::metal_api::Id || our_caps().apiId == rhi::metal4_api::Id;
		}

		template <class HandleT>
		[[nodiscard]] HandleT stranger(const bool fromOtherDevice) const AZO_NOEXCEPT
		{
			if (!fromOtherDevice)
			{
				return HandleT{};
			}

			return HandleT{
				.index		= rhi::detail_rhi::compose_index(rhi::detail_rhi::tag_of_index(m_theirBuffer.index), 0),
				.generation = 1,
			};
		}

		class operands final
		{
		public:
			operands(const command_handle_test & suite, const std::uint32_t bad, const bool fromOtherDevice) AZO_NOEXCEPT
				: m_suite(&suite),
				  m_bad(bad),
				  m_fromOtherDevice(fromOtherDevice)
			{
			}

			template <class HandleT>
			[[nodiscard]] HandleT operator()(const std::uint32_t slot, const HandleT valid) const AZO_NOEXCEPT
			{
				return slot == m_bad ? m_suite->stranger<HandleT>(m_fromOtherDevice) : valid;
			}

		private:
			const command_handle_test * m_suite;
			std::uint32_t m_bad;
			bool m_fromOtherDevice;
		};

		// A default handle leaves an optional operand out so only a foreign handle is bad there.
		enum class operand : std::uint8_t
		{
			eRequired,
			eOptional,
		};

		enum class scope : std::uint8_t
		{
			eAnywhere,
			eInsideRendering,
			eOutsideRendering,
		};

		[[nodiscard]] azo::array<rhi::rendering_attachment, 1> colors(const rhi::texture_view_handle view) const AZO_NOEXCEPT
		{
			return {
				rhi::rendering_attachment{
					.view  = view,
					.state = {
						.use	= rhi::resource_use::eColorTarget,
						.stages = rhi::stage::eColorOutput,
					},
					.load  = rhi::load_op::eClear,
					.store = rhi::store_op::eStore,
				},
			};
		}

		[[nodiscard]] rhi::begin_rendering_desc scope_over(const std::span<const rhi::rendering_attachment> attachments) const AZO_NOEXCEPT
		{
			return rhi::begin_rendering_desc{
				.colors = attachments,
				.width	= test::samples::TextureDim,
				.height = test::samples::TextureDim,
				.layers = 1,
			};
		}

		enum class list_state : std::uint8_t
		{
			eRendering,
			eRecording,
			eEnded,
			eNeverBegun,
		};

		static constexpr azo::array EveryState{ list_state::eRendering, list_state::eRecording, list_state::eEnded, list_state::eNeverBegun };

		[[nodiscard]] static const char * describe(const list_state state) AZO_NOEXCEPT
		{
			switch (state)
			{
			case list_state::eRendering:  return " inside a rendering scope";
			case list_state::eRecording:  return " outside a rendering scope";
			case list_state::eEnded:	  return " after the list ended";
			case list_state::eNeverBegun: return " on a list that never began";
			}

			return "";
		}

		[[nodiscard]] static constexpr bool refuses(const scope takes, const list_state state) AZO_NOEXCEPT
		{
			switch (state)
			{
			case list_state::eRendering:  return takes == scope::eOutsideRendering;
			case list_state::eRecording:  return takes == scope::eInsideRendering;
			case list_state::eEnded:
			case list_state::eNeverBegun: break;
			}

			return true;
		}

		template <class Call>
		void call_in(const list_state state, const operands & with, Call & call)
		{
			m_accepted = false;
			m_answer   = {};
			if (state == list_state::eNeverBegun)
			{
				rhi::command_pool pool = ours().create_command_pool(test::samples::command_pool(rhi::queue_type::eGraphics), m_answer);
				ASSERT_TRUE(test::ok(pool.is_valid(), m_answer));
				rhi::command_list list = pool.allocate("azoth.rhi.test.neverBegun", m_answer);
				ASSERT_TRUE(test::ok(list.is_valid(), m_answer));
				m_accepted = call(list, with, m_answer);

				return;
			}

			test::recording recording(ours());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array attachments = colors(m_view);
			rhi::error scopeError{};
			if (state == list_state::eRendering)
			{
				ASSERT_TRUE(test::ok(recording.list().begin_rendering(scope_over(attachments), scopeError), scopeError));
			}

			if (state == list_state::eEnded)
			{
				ASSERT_TRUE(recording.end());
			}

			m_accepted = call(recording.list(), with, m_answer);

			if (state == list_state::eRendering)
			{
				AZO_DISCARD(recording.list().end_rendering(scopeError));
			}

			if (state != list_state::eEnded)
			{
				AZO_DISCARD(recording.end());
			}
		}

		// Invalid handles take precedence over list-state errors.
		template <class Call>
		void expect_bad_operands(const char * entry, const bool has, const std::initializer_list<operand> slots, Call && call)
		{
			std::uint32_t slot = 0;
			for (const operand kind : slots)
			{
				for (const bool fromOtherDevice : { false, true })
				{
					if (!fromOtherDevice && kind == operand::eOptional)
					{
						continue;
					}

					for (const list_state state : EveryState)
					{
						SCOPED_TRACE(testing::Message()
									 << entry << " operand " << slot << (fromOtherDevice ? " holding another device's handle" : " holding a default handle")
									 << describe(state));
						call_in(state, operands(*this, slot, fromOtherDevice), call);

						if (HasFatalFailure())
						{
							return;
						}

						EXPECT_FALSE(m_accepted) << entry << " accepted a handle this device did not create";
						EXPECT_EQ(m_answer.code, has ? rhi::error_code::eInvalidHandle : rhi::error_code::eUnsupportedFeature) << test::describe(m_answer);
					}
				}

				++slot;
			}
		}

		template <class Call>
		void expect_state_refusals(const char * entry, const bool has, const scope takes, Call && call)
		{
			for (const list_state state : EveryState)
			{
				if (!refuses(takes, state))
				{
					continue;
				}

				SCOPED_TRACE(testing::Message() << entry << " with every handle valid" << describe(state));
				call_in(state, operands(*this, NoOperand, false), call);

				if (HasFatalFailure())
				{
					return;
				}

				EXPECT_FALSE(m_accepted) << entry << " was recorded into a list that cannot take it";
				EXPECT_EQ(m_answer.code, has ? rhi::error_code::eInvalidState : rhi::error_code::eUnsupportedFeature) << test::describe(m_answer);
			}
		}

		void say_unsupported(const char * entry, const bool has)
		{
			if (!has)
			{
				AZO_RHI_REQUIRE_SUPPORTED(false, m_answer, entry);
			}
		}

		template <class Call>
		void expect_entry(const char * entry, const bool has, const std::initializer_list<operand> slots, const scope takes, Call && call)
		{
			expect_bad_operands(entry, has, slots, call);
			expect_state_refusals(entry, has, takes, call);
			say_unsupported(entry, has);
		}

		std::unique_ptr<test::device_harness> m_ours;
		std::unique_ptr<test::device_harness> m_theirs;
		rhi::buffer_handle m_theirBuffer{};
		rhi::buffer_handle m_buffer{};
		rhi::texture_handle m_target{};
		rhi::texture_view_handle m_view{};
		rhi::query_pool_handle m_pool{};
		rhi::ray_tracing_pipeline_handle m_rayPipeline{};
		rhi::acceleration_structure_handle m_structure{};
		rhi::error m_answer{};
		bool m_accepted = false;
	};

	AZO_RHI_BACKEND_SUITE(command_handle_test);

	TEST_P(command_handle_test, BeginRenderingRefusesAColorViewThisDeviceDidNotCreate)
	{
		expect_entry("beginRendering",
			true,
			{ operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array attachments = colors(with(0, m_view));
				return list.begin_rendering(scope_over(attachments), callError);
			});
	}

	TEST_P(command_handle_test, BeginRenderingRefusesADepthViewThisDeviceDidNotCreate)
	{
		expect_bad_operands("beginRendering",
			true,
			{ operand::eRequired },
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array attachments   = colors(m_view);
				rhi::begin_rendering_desc desc = scope_over(attachments);
				const rhi::rendering_attachment depth
				{
					.view  = with(0, rhi::texture_view_handle{}),
					.state = { .use = rhi::resource_use::eDepthStencilTarget },
				};
				desc.depthStencil = &depth;
				return list.begin_rendering(desc, callError);
			});
	}

	TEST_P(command_handle_test, BeginRenderingRefusesATimestampPoolThisDeviceDidNotCreate)
	{
		const bool has = our_caps().supportsTimestampQueries;
		expect_bad_operands("beginRendering with timestamps",
			has,
			{ operand::eRequired },
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array attachments   = colors(m_view);
				rhi::begin_rendering_desc desc = scope_over(attachments);
				const rhi::rendering_timestamp_writes writes
				{
					.pool		= with(0, m_pool),
					.beginQuery = 0,
					.endQuery	= 1,
				};
				desc.timestamps = &writes;
				return list.begin_rendering(desc, callError);
			});
		say_unsupported("beginRendering with timestamps", has);
	}

	TEST_P(command_handle_test, SetGraphicsPipelineRefusesAPipelineThisDeviceDidNotCreate)
	{
		const auto call = [&](rhi::command_list & list, const operands & with, rhi::error & callError, const rhi::graphics_pipeline_handle pipeline)
		{
			return list.set_graphics_pipeline(with(0, pipeline), callError);
		};
		expect_bad_operands("setGraphicsPipeline",
			true,
			{ operand::eRequired },
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return call(list, with, callError, {});
			});

		rhi::error error{};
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
		const rhi::descriptor_set_layout_handle setLayout = ours().create_descriptor_set_layout(
			rhi::descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "azoth.rhi.test.drawSet",
			},
			error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));
		const azo::array sets{ setLayout };
		const rhi::pipeline_layout_handle layout = ours().create_pipeline_layout(
			rhi::pipeline_layout_desc{
				.sets	   = sets,
				.debugName = "azoth.rhi.test.drawLayout",
			},
			error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const azo::array shaders = draw_shaders(our_caps().apiId);
		const rhi::vertex_input_desc vertexInput{};
		rhi::graphics_pipeline_desc desc{};
		desc.layout							 = layout;
		desc.shaders						 = shaders;
		desc.vertexInput					 = &vertexInput;
		desc.raster.cullMode				 = rhi::cull_mode::eNone;
		desc.renderTarget.colorFormats.at(0) = rhi::format::eR32Float;
		desc.renderTarget.colorFormatCount	 = 1;
		desc.blend.attachmentCount			 = 1;
		desc.debugName						 = "azoth.rhi.test.draw";

		const rhi::graphics_pipeline_handle pipeline = ours().create_graphics_pipeline(desc, error);
		ASSERT_TRUE(test::ok(pipeline.is_valid(), error));

		expect_state_refusals("setGraphicsPipeline",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return call(list, with, callError, pipeline);
			});

		EXPECT_TRUE(test::ok(ours().destroy(pipeline, {}, &error), error));
		EXPECT_TRUE(test::ok(ours().destroy(layout, {}, &error), error));
		EXPECT_TRUE(test::ok(ours().destroy(setLayout, {}, &error), error));
	}

	TEST_P(command_handle_test, SetComputePipelineRefusesAPipelineThisDeviceDidNotCreate)
	{
		const auto call = [&](rhi::command_list & list, const operands & with, rhi::error & callError, const rhi::compute_pipeline_handle pipeline)
		{
			return list.set_compute_pipeline(with(0, pipeline), callError);
		};
		expect_bad_operands("setComputePipeline",
			true,
			{ operand::eRequired },
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return call(list, with, callError, {});
			});

		AZO_RHI_REQUIRE_CAP(our_caps().apiId != rhi::d3d12_api::Id, "a compute kernel this suite carries no DXIL for");

		rhi::error error{};
		const rhi::pipeline_layout_handle layout =
			ours().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.kernelLayout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));
		const rhi::compute_pipeline_handle pipeline = ours().create_compute_pipeline(
			rhi::compute_pipeline_desc{
				.layout	   = layout,
				.shader	   = empty_kernel(our_caps().supportsShaderSource),
				.debugName = "azoth.rhi.test.kernel",
			},
			error);
		ASSERT_TRUE(test::ok(pipeline.is_valid(), error));

		expect_state_refusals("setComputePipeline",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return call(list, with, callError, pipeline);
			});

		EXPECT_TRUE(test::ok(ours().destroy(pipeline, {}, &error), error));
		EXPECT_TRUE(test::ok(ours().destroy(layout, {}, &error), error));
	}

	TEST_P(command_handle_test, BindDescriptorSetRefusesASetThisDeviceDidNotCreate)
	{
		rhi::error error{};
		const test::samples::uniform_layout setLayout;
		const rhi::descriptor_set_layout_handle set = ours().create_descriptor_set_layout(setLayout.desc(), error);
		ASSERT_TRUE(test::ok(set.is_valid(), error));
		const test::samples::simple_pipeline_layout pipelineLayout(set);
		const rhi::pipeline_layout_handle layout = ours().create_pipeline_layout(pipelineLayout.desc(), error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));
		rhi::descriptor_arena arena = ours().create_descriptor_arena(test::samples::descriptor_arena(), error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));
		const rhi::descriptor_set_handle bound = arena.allocate(rhi::descriptor_set_alloc_desc{ .layout = set }, error);
		ASSERT_TRUE(test::ok(bound.is_valid(), error));

		expect_entry("bindDescriptorSet",
			true,
			{ operand::eRequired },
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.bind_descriptor_set(layout, 0, with(0, bound), {}, callError);
			});

		EXPECT_TRUE(test::ok(ours().destroy(layout, {}, &error), error));
		EXPECT_TRUE(test::ok(ours().destroy(set, {}, &error), error));
	}

	TEST_P(command_handle_test, SetVertexBufferRefusesABufferThisDeviceDidNotCreate)
	{
		expect_entry("setVertexBuffer",
			true,
			{ operand::eRequired },
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.set_vertex_buffer(0, with(0, m_buffer), 0, callError);
			});
	}

	TEST_P(command_handle_test, SetIndexBufferRefusesABufferThisDeviceDidNotCreate)
	{
		expect_entry("setIndexBuffer",
			true,
			{ operand::eRequired },
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.set_index_buffer(with(0, m_buffer), 0, true, callError);
			});
	}

	TEST_P(command_handle_test, DrawIndirectRefusesAnArgumentBufferThisDeviceDidNotCreate)
	{
		expect_entry("drawIndirect",
			true,
			{ operand::eRequired },
			scope::eInsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.draw_indirect(with(0, m_buffer), 0, 1, 16, callError);
			});
	}

	TEST_P(command_handle_test, DrawIndexedIndirectRefusesAnArgumentBufferThisDeviceDidNotCreate)
	{
		expect_entry("drawIndexedIndirect",
			true,
			{ operand::eRequired },
			scope::eInsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.draw_indexed_indirect(with(0, m_buffer), 0, 1, 20, callError);
			});
	}

	TEST_P(command_handle_test, DispatchIndirectRefusesAnArgumentBufferThisDeviceDidNotCreate)
	{
		expect_entry("dispatchIndirect",
			true,
			{ operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.dispatch_indirect(with(0, m_buffer), 0, callError);
			});
	}

	TEST_P(command_handle_test, CopyBufferRefusesABufferThisDeviceDidNotCreate)
	{
		expect_entry("copyBuffer",
			true,
			{ operand::eRequired, operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.copy_buffer(with(0, m_buffer), 0, with(1, m_buffer), 0, 16, callError);
			});
	}

	TEST_P(command_handle_test, CopyBufferToTextureRefusesAResourceThisDeviceDidNotCreate)
	{
		expect_entry("copyBufferToTexture",
			true,
			{ operand::eRequired, operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array regions{ rhi::buffer_texture_copy{} };
				return list.copy_buffer_to_texture(with(0, m_target), with(1, m_buffer), regions, callError);
			});
	}

	TEST_P(command_handle_test, CopyTextureToBufferRefusesAResourceThisDeviceDidNotCreate)
	{
		expect_entry("copyTextureToBuffer",
			true,
			{ operand::eRequired, operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array regions{ rhi::buffer_texture_copy{} };
				return list.copy_texture_to_buffer(with(0, m_buffer), with(1, m_target), regions, callError);
			});
	}

	TEST_P(command_handle_test, CopyTextureRefusesATextureThisDeviceDidNotCreate)
	{
		expect_entry("copyTexture",
			true,
			{ operand::eRequired, operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array regions{ rhi::texture_copy{} };
				return list.copy_texture(with(0, m_target), with(1, m_target), regions, callError);
			});
	}

	TEST_P(command_handle_test, ClearBufferRefusesABufferThisDeviceDidNotCreate)
	{
		expect_entry("clearBuffer",
			true,
			{ operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.clear_buffer(with(0, m_buffer), 0, 16, 0, callError);
			});
	}

	TEST_P(command_handle_test, ClearTextureRefusesATextureThisDeviceDidNotCreate)
	{
		expect_entry("clearTexture",
			true,
			{ operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array ranges{ test::samples::whole_color_range() };
				return list.clear_texture(with(0, m_target), rhi::clear_color{}, ranges, callError);
			});
	}

	TEST_P(command_handle_test, ResolveTextureRefusesATextureThisDeviceDidNotCreate)
	{
		expect_entry("resolveTexture",
			true,
			{ operand::eRequired, operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array regions{ rhi::texture_resolve{} };
				return list.resolve_texture(with(0, m_target), with(1, m_target), regions, callError);
			});
	}

	TEST_P(command_handle_test, BlitRefusesATextureThisDeviceDidNotCreate)
	{
		expect_entry("blit",
			our_caps().supportsScaledBlit,
			{ operand::eRequired, operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array regions{ rhi::texture_blit{} };
				return list.blit(with(0, m_target), with(1, m_target), regions, rhi::filter::eNearest, callError);
			});
	}

	TEST_P(command_handle_test, GenerateMipsRefusesATextureThisDeviceDidNotCreate)
	{
		expect_entry("generateMips",
			true,
			{ operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.generate_mips(with(0, m_target), callError);
			});
	}

	TEST_P(command_handle_test, BarriersRefuseAResourceThisDeviceDidNotCreate)
	{
		expect_entry("barriers",
			true,
			{ operand::eRequired, operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array buffers{ rhi::buffer_barrier{ .buffer = with(0, m_buffer) } };
				const azo::array textures
				{
					rhi::texture_barrier{
						.texture = with(1, m_target),
						.range	 = test::samples::whole_color_range(),
					},
				};

				return list.barriers(
					rhi::barrier_batch{
						.buffers  = buffers,
						.textures = textures,
					},
					callError);
			});
	}

	TEST_P(command_handle_test, AliasBarriersRefuseAResourceThisDeviceDidNotCreate)
	{
		expect_entry("aliasBarriers",
			true,
			{ operand::eOptional, operand::eOptional, operand::eOptional, operand::eOptional },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array barriers
				{
					rhi::alias_barrier{
						.beforeBuffer  = with(0, m_buffer),
						.beforeTexture = with(1, rhi::texture_handle{}),
						.afterBuffer   = with(2, rhi::buffer_handle{}),
						.afterTexture  = with(3, m_target),
					},
				};

				return list.alias_barriers(barriers, callError);
			});
	}

	TEST_P(command_handle_test, DrawIndirectCountRefusesABufferThisDeviceDidNotCreate)
	{
		expect_entry("drawIndirectCount",
			our_caps().supportsIndirectCount,
			{ operand::eRequired, operand::eRequired },
			scope::eInsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.draw_indirect_count(with(0, m_buffer), 0, with(1, m_buffer), 0, 1, 16, callError);
			});
	}

	TEST_P(command_handle_test, DrawIndexedIndirectCountRefusesABufferThisDeviceDidNotCreate)
	{
		expect_entry("drawIndexedIndirectCount",
			our_caps().supportsIndirectCount,
			{ operand::eRequired, operand::eRequired },
			scope::eInsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.draw_indexed_indirect_count(with(0, m_buffer), 0, with(1, m_buffer), 0, 1, 20, callError);
			});
	}

	TEST_P(command_handle_test, ResetQueryPoolRefusesAPoolThisDeviceDidNotCreate)
	{
		expect_entry("resetQueryPool",
			our_caps().supportsTimestampQueries,
			{ operand::eRequired },
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.reset_query_pool(with(0, m_pool), 0, 1, callError);
			});
	}

	TEST_P(command_handle_test, WriteTimestampRefusesAPoolThisDeviceDidNotCreate)
	{
		expect_entry("writeTimestamp",
			our_caps().supportsTimestampQueries,
			{ operand::eRequired },
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.write_timestamp(with(0, m_pool), 0, rhi::stage::eAllCommands, callError);
			});
	}

	TEST_P(command_handle_test, BeginQueryRefusesAPoolThisDeviceDidNotCreate)
	{
		expect_entry("beginQuery",
			our_caps().supportsTimestampQueries && !is_metal(),
			{ operand::eRequired },
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.begin_query(with(0, m_pool), 0, callError);
			});
	}

	TEST_P(command_handle_test, EndQueryRefusesAPoolThisDeviceDidNotCreate)
	{
		expect_entry("endQuery",
			our_caps().supportsTimestampQueries && !is_metal(),
			{ operand::eRequired },
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.end_query(with(0, m_pool), 0, callError);
			});
	}

	TEST_P(command_handle_test, ResolveQueryDataRefusesAPoolOrBufferThisDeviceDidNotCreate)
	{
		expect_entry("resolveQueryData",
			our_caps().supportsTimestampQueries,
			{ operand::eRequired, operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.resolve_query_data(with(0, m_pool), 0, 1, with(1, m_buffer), 0, callError);
			});
	}

	TEST_P(command_handle_test, SetRayTracingPipelineRefusesAPipelineThisDeviceDidNotCreate)
	{
		expect_entry("setRayTracingPipeline",
			our_caps().supportsRayTracing,
			{ operand::eRequired },
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.set_ray_tracing_pipeline(with(0, m_rayPipeline), callError);
			});
	}

	TEST_P(command_handle_test, CopyAccelerationStructureRefusesAStructureThisDeviceDidNotCreate)
	{
		expect_entry("copyAccelerationStructure",
			our_caps().supportsRayTracing,
			{ operand::eRequired, operand::eRequired },
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.copy_acceleration_structure(with(0, m_structure), with(1, m_structure), callError);
			});
	}

	TEST_P(command_handle_test, CompactAccelerationStructureRefusesAStructureThisDeviceDidNotCreate)
	{
		expect_entry("compactAccelerationStructure",
			our_caps().supportsRayTracing,
			{ operand::eRequired, operand::eRequired },
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				return list.compact_acceleration_structure(with(0, m_structure), with(1, m_structure), callError);
			});
	}

	TEST_P(command_handle_test, BuildAccelerationStructuresRefusesAStructureOrBufferThisDeviceDidNotCreate)
	{
		expect_entry("buildAccelerationStructures",
			our_caps().supportsRayTracing,
			{ operand::eRequired, operand::eRequired, operand::eRequired, operand::eRequired, operand::eRequired, operand::eOptional },
			scope::eAnywhere,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const azo::array geometries
				{
					rhi::acceleration_structure_geometry_desc{
						.vertexBuffer	= with(4, m_buffer),
						.vertexStride	= 12,
						.indexBuffer	= with(5, m_buffer),
						.primitiveCount = 1,
					},
				};
				const azo::array builds
				{
					rhi::acceleration_structure_build_desc{
						.dst			= with(0, m_structure),
						.src			= with(2, m_structure),
						.mode			= rhi::acceleration_structure_build_mode::eUpdate,
						.geometries		= geometries,
						.instanceBuffer = with(3, m_buffer),
						.instanceCount	= 1,
						.scratchBuffer	= with(1, m_buffer),
					},
				};

				return list.build_acceleration_structures(builds, callError);
			});
	}

	TEST_P(command_handle_test, TraceRaysRefusesAShaderBindingTableBufferThisDeviceDidNotCreate)
	{
		const auto region = [](const rhi::buffer_handle buffer)
		{
			return rhi::shader_binding_table_region{
				.buffer = buffer,
				.size	= 64,
				.stride = 64,
			};
		};
		expect_entry("traceRays",
			our_caps().supportsRayTracing,
			{ operand::eRequired, operand::eRequired, operand::eRequired, operand::eRequired },
			scope::eOutsideRendering,
			[&](rhi::command_list & list, const operands & with, rhi::error & callError)
			{
				const rhi::shader_binding_table_desc table
				{
					.rayGeneration = region(with(0, m_buffer)),
					.miss		   = region(with(1, m_buffer)),
					.hit		   = region(with(2, m_buffer)),
					.callable	   = region(with(3, m_buffer)),
				};

				return list.trace_rays(table, 1, 1, 1, callError);
			});
	}

	TEST_P(command_handle_test, TraceRaysDoesNotLookAtTheBufferOfARegionWithNoBytes)
	{
		AZO_RHI_REQUIRE_CAP(our_caps().supportsRayTracing, "ray tracing");

		test::recording recording(ours());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
		ASSERT_TRUE(recording.end());

		const rhi::shader_binding_table_desc table
		{
			.rayGeneration = {
				.buffer = m_buffer,
				.size	= 64,
				.stride = 64,
			},
			.miss	  = { .buffer = stranger<rhi::buffer_handle>(true) },
			.hit	  = { .buffer = stranger<rhi::buffer_handle>(true) },
			.callable = { .buffer = stranger<rhi::buffer_handle>(true) },
		};
		rhi::error callError{};
		EXPECT_FALSE(recording.list().trace_rays(table, 1, 1, 1, callError));
		EXPECT_EQ(callError.code, rhi::error_code::eInvalidState)
			<< "a region of no bytes names no buffer so the ended list is what refuses: " << test::describe(callError);
	}

	TEST_P(command_handle_test, DrawsAreRefusedOutsideARenderingScope)
	{
		expect_state_refusals("draw",
			true,
			scope::eInsideRendering,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.draw(3, 1, 0, 0, callError);
			});
		expect_state_refusals("drawIndexed",
			true,
			scope::eInsideRendering,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.draw_indexed(3, 1, 0, 0, 0, callError);
			});
		expect_state_refusals("endRendering",
			true,
			scope::eInsideRendering,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.end_rendering(callError);
			});
	}

	TEST_P(command_handle_test, DispatchIsRefusedInsideARenderingScopeAndOnAClosedList)
	{
		expect_state_refusals("dispatch",
			true,
			scope::eOutsideRendering,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.dispatch(1, 1, 1, callError);
			});
	}

	TEST_P(command_handle_test, DynamicStateIsRefusedOnAListThatIsNotRecording)
	{
		expect_state_refusals("setViewport",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.set_viewport(
					rhi::viewport{
						.width	= 8.0f,
						.height = 8.0f,
					},
					callError);
			});
		expect_state_refusals("setScissor",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.set_scissor(
					rhi::rect_2d{
						.width	= 8,
						.height = 8,
					},
					callError);
			});
		expect_state_refusals("setBlendConstants",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.set_blend_constants(0.0f, 0.0f, 0.0f, 0.0f, callError);
			});
		expect_state_refusals("setStencilReference",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.set_stencil_reference(0, callError);
			});
		expect_state_refusals("setDepthBias",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.set_depth_bias(0.0f, 0.0f, 0.0f, callError);
			});
	}

	TEST_P(command_handle_test, PushConstantsAreRefusedOnAListThatIsNotRecording)
	{
		rhi::error error{};
		const test::samples::uniform_layout setLayout;
		const rhi::descriptor_set_layout_handle set = ours().create_descriptor_set_layout(setLayout.desc(), error);
		ASSERT_TRUE(test::ok(set.is_valid(), error));
		const test::samples::simple_pipeline_layout pipelineLayout(set);
		const rhi::pipeline_layout_handle layout = ours().create_pipeline_layout(pipelineLayout.desc(), error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const azo::array<std::uint32_t, 4> words{};
		expect_state_refusals("pushConstants",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.push_constants(layout, rhi::shader_stage::eAll, 0, sizeof(words), words.data(), callError);
			});

		EXPECT_TRUE(test::ok(ours().destroy(layout, {}, &error), error));
		EXPECT_TRUE(test::ok(ours().destroy(set, {}, &error), error));
	}

	TEST_P(command_handle_test, DebugLabelsAreRefusedOnAListThatIsNotRecording)
	{
		expect_state_refusals("beginDebugLabel",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.begin_debug_label("azoth.rhi.test.label", 0, callError);
			});
		expect_state_refusals("endDebugLabel",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				return list.end_debug_label(callError);
			});
	}

	TEST_P(command_handle_test, NativeMutationIsRefusedOnAListThatIsNotRecording)
	{
		const auto escape = [&](rhi::command_list & list) -> const rhi::native_escape_api *
		{
			const rhi::command_list_blocks * const blocks =
				rhi::detail_rhi::facade_builder::blocks_of(ours())->command_list(rhi::detail_rhi::facade_builder::impl_of(list));

			return blocks != nullptr ? blocks->nativeEscape : nullptr;
		};

		const rhi::native_mutation_desc nothing{};

		expect_state_refusals("beginNativeMutation",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				const rhi::native_escape_api * const block = escape(list);
				if (block == nullptr || block->beginNativeMutation == nullptr)
				{
					callError = rhi::error{
						.code	 = rhi::error_code::eUnsupportedFeature,
						.message = "this list publishes no native escape block",
					};

					return false;
				}

				return block->beginNativeMutation(rhi::detail_rhi::facade_builder::impl_of(list), our_caps().apiId, nothing, &callError);
			});
		expect_state_refusals("endNativeMutation",
			true,
			scope::eAnywhere,
			[&](rhi::command_list & list, [[maybe_unused]] const operands & with, rhi::error & callError)
			{
				const rhi::native_escape_api * const block = escape(list);
				if (block == nullptr || block->endNativeMutation == nullptr)
				{
					callError = rhi::error{
						.code	 = rhi::error_code::eUnsupportedFeature,
						.message = "this list publishes no native escape block",
					};

					return false;
				}

				return block->endNativeMutation(rhi::detail_rhi::facade_builder::impl_of(list), nothing, &callError);
			});
	}

} // namespace
