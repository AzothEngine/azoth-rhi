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

#include "azoth/core/platform/tsc_clock.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "dispatch/indirect.hpp"
#include "shared/options.hpp"
#include "shared/pass_plan.hpp"
#include "shared/shapes.hpp"
#include "shared/spread_gate.hpp"
#include "tracy_lifetime.hpp"

#include <benchmark/benchmark.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <print>
#include <string>
#include <string_view>
#include <utility>

namespace rhi = azo::rhi;

using bench::indirect_api;
using bench::kind;
using bench::PushConstantBytes;
using bench::ScratchBufferBytes;
using bench::TargetExtent;
using bench::workload;

namespace
{

	constexpr std::uint64_t PassTimeoutNanoseconds = 30'000'000'000;

	constexpr const char * IndirectCounter	 = "indirect_ns";
	constexpr const char * DeltaCounter		 = "delta_ns";
	constexpr const char * DeltaShareCounter = "delta_pct";

	constexpr std::size_t CommandCeiling = 4'000'000;

	constexpr double PreferredMinTimeSeconds = 0.1;

	constexpr double MaxSpreadPercent = 2.0;

	constexpr azo::array SweptModes{ rhi::validation_mode::eOff, rhi::validation_mode::eReleaseLight, rhi::validation_mode::eDeveloper };

	constexpr azo::array<std::uint32_t, 4> OpaqueShader{};

	struct fixture final
	{
		rhi::validation_mode validation = rhi::validation_mode::eOff;

		rhi::unique_device owned{};
		rhi::device device{};
		rhi::queue queue;
		rhi::command_pool pool;
		rhi::descriptor_arena arena;

		rhi::texture_view_handle view{};
		rhi::timeline_handle timeline{};
		rhi::descriptor_set_layout_handle setLayout{};

		workload work{};

		azo::array<rhi::texture_barrier, 1> toAttachment{};
		azo::array<rhi::rendering_attachment, 1> colors{};

		std::uint64_t submitted = 0;

		std::string_view gap;
	};

	[[nodiscard]] bool create_fixture(::fixture & fixture, const rhi::validation_mode validation)
	{
		fixture.validation = validation;

		rhi::backend_selection backends{ rhi::backend_preference{ .requested = "null" } };
		if (!backends.honored_request())
		{
			std::println("this build has no null backend, which is the only one this benchmark measures");
			return false;
		}

		rhi::device_desc deviceDesc{};
		deviceDesc.validation		= validation;
		deviceDesc.requireSwapchain = false;
		deviceDesc.debugName		= "bench.dispatch";

		rhi::result<rhi::unique_device> created = backends.create_device(deviceDesc);
		if (!created)
		{
			bench::report_error("failed to create a device", created.get_error());
			return false;
		}

		fixture.owned  = std::move(created).value();
		fixture.device = fixture.owned.get();

		rhi::device dev = fixture.device;
		rhi::error error{};

		const rhi::texture_desc targetDesc
		{
			.type	   = rhi::texture_type::eTex2D,
			.format	   = rhi::format::eRGBA8UNorm,
			.width	   = TargetExtent,
			.height	   = TargetExtent,
			.usage	   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eColorAttachment),
			.debugName = "bench.colorTarget",
		};

		fixture.work.target = dev.create_texture(targetDesc, error);
		fixture.view		= dev.create_texture_view(fixture.work.target, rhi::texture_view_desc{ .debugName = "bench.colorTargetView" }, error);
		fixture.timeline	= dev.create_timeline(rhi::timeline_desc{ .debugName = "bench.timeline" }, error);
		fixture.queue		= dev.get_queue(rhi::queue_type::eGraphics, 0, error);
		fixture.pool		= dev.create_command_pool(rhi::command_pool_desc{ .debugName = "bench.pool" }, error);
		if (!fixture.work.target.is_valid() || !fixture.view.is_valid() || !fixture.timeline.is_valid() || !fixture.queue.is_valid() ||
			!fixture.pool.is_valid())
		{
			bench::report_error("failed to create the recording resources", error);
			return false;
		}

		const rhi::buffer_desc scratchDesc
		{
			.size	   = ScratchBufferBytes,
			.usage	   = rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage) | rhi::buffer_usage::eIndex,
			.debugName = "bench.scratch",
		};
		fixture.work.scratch = dev.create_buffer(scratchDesc, error);

		const azo::array bindings
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eStorageBuffer,
				.count	 = 1,
				.stages	 = rhi::flags<rhi::shader_stage>(rhi::shader_stage::eVertex) | rhi::shader_stage::eFragment,
			},
		};
		fixture.setLayout = dev.create_descriptor_set_layout(
			rhi::descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "bench.setLayout",
			},
			error);

		const azo::array setLayouts{ fixture.setLayout };
		const azo::array pushRanges
		{
			rhi::push_constant_range{
				.stages = rhi::flags<rhi::shader_stage>(rhi::shader_stage::eVertex) | rhi::shader_stage::eFragment,
				.offset = 0,
				.size	= PushConstantBytes,
			},
		};
		fixture.work.layout = dev.create_pipeline_layout(
			rhi::pipeline_layout_desc{
				.sets		   = setLayouts,
				.pushConstants = pushRanges,
				.debugName	   = "bench.pipelineLayout",
			},
			error);

		fixture.arena = dev.create_descriptor_arena(
			rhi::descriptor_arena_desc{
				.type			= rhi::descriptor_arena_type::ePersistent,
				.maxSets		= 1,
				.maxDescriptors = 1,
				.debugName		= "bench.arena",
			},
			error);
		if (!fixture.work.scratch.is_valid() || !fixture.setLayout.is_valid() || !fixture.work.layout.is_valid() || !fixture.arena.is_valid())
		{
			bench::report_error("failed to create the binding resources", error);
			return false;
		}

		fixture.work.set = fixture.arena.allocate(
			rhi::descriptor_set_alloc_desc{
				.layout	   = fixture.setLayout,
				.debugName = "bench.set",
			},
			error);
		if (!fixture.work.set.is_valid())
		{
			bench::report_error("failed to allocate the descriptor set", error);
			return false;
		}

		const azo::array writes
		{
			rhi::descriptor_write_buffer{
				.set	 = fixture.work.set,
				.binding = 0,
				.type	 = rhi::descriptor_type::eStorageBuffer,
				.buffer	 = fixture.work.scratch,
			},
		};
		if (!dev.update_descriptors(writes, error))
		{
			bench::report_error("failed to write the descriptor set", error);
			return false;
		}

		const azo::array shaders
		{
			rhi::shader_binary{
				.stage		= rhi::shader_stage::eVertex,
				.format		= rhi::shader_binary_format::eBackendNative,
				.data		= OpaqueShader.data(),
				.size		= OpaqueShader.size() * sizeof(std::uint32_t),
				.entryPoint = "vertexMain",
				.isSource	= false,
			},
			rhi::shader_binary{
				.stage		= rhi::shader_stage::eFragment,
				.format		= rhi::shader_binary_format::eBackendNative,
				.data		= OpaqueShader.data(),
				.size		= OpaqueShader.size() * sizeof(std::uint32_t),
				.entryPoint = "fragmentMain",
				.isSource	= false,
			},
		};

		const rhi::vertex_input_desc vertexInput{};
		rhi::graphics_pipeline_desc pipelineDesc{};
		pipelineDesc.layout							 = fixture.work.layout;
		pipelineDesc.shaders						 = shaders;
		pipelineDesc.vertexInput					 = &vertexInput;
		pipelineDesc.raster.cullMode				 = rhi::cull_mode::eNone;
		pipelineDesc.renderTarget.colorFormats.at(0) = rhi::format::eRGBA8UNorm;
		pipelineDesc.renderTarget.colorFormatCount	 = 1;
		pipelineDesc.blend.attachmentCount			 = 1;
		pipelineDesc.dynamicStates					 = rhi::flags<rhi::dynamic_state>(rhi::dynamic_state::eViewport) | rhi::dynamic_state::eScissor;
		pipelineDesc.debugName						 = "bench.pipeline";

		fixture.work.pipeline = dev.create_graphics_pipeline(pipelineDesc, error);
		if (!fixture.work.pipeline.is_valid())
		{
			fixture.gap = "no pipeline: the Null backend turned the pipeline desc down";
		}

		fixture.toAttachment.at(0) = rhi::texture_barrier{
			.texture = fixture.work.target,
			.before	 = { .use = rhi::resource_use::eDiscard },
			.after	 = {
				.use	= rhi::resource_use::eColorTarget,
				.stages = rhi::stage::eColorOutput,
			},
		};
		fixture.work.holdBarrier.at(0) = rhi::texture_barrier{
			.texture = fixture.work.target,
			.before	 = {
				.use	= rhi::resource_use::eColorTarget,
				.stages = rhi::stage::eColorOutput,
			},
			.after = {
				.use	= rhi::resource_use::eColorTarget,
				.stages = rhi::stage::eColorOutput,
			},
		};
		fixture.colors.at(0) = rhi::rendering_attachment{
			.view  = fixture.view,
			.state = {
				.use	= rhi::resource_use::eColorTarget,
				.stages = rhi::stage::eColorOutput,
			},
			.load		= rhi::load_op::eClear,
			.store		= rhi::store_op::eStore,
			.clearColor = {
				.r = 0.0f,
				.g = 0.0f,
				.b = 0.0f,
				.a = 1.0f,
			},
		};

		return true;
	}

	void destroy_fixture(::fixture & fixture)
	{
		if (!fixture.device.is_valid())
		{
			return;
		}

		const rhi::destroy_desc idle{ .policy = rhi::destroy_policy::eRequireAlreadyIdle };
		if (fixture.work.pipeline.is_valid())
		{
			fixture.device.destroy(fixture.work.pipeline, idle);
		}

		fixture.device.destroy(fixture.work.layout, idle);
		fixture.device.destroy(fixture.setLayout, idle);
		fixture.device.destroy(fixture.work.scratch, idle);
		fixture.device.destroy(fixture.view, idle);
		fixture.device.destroy(fixture.work.target, idle);
		fixture.device.destroy(fixture.timeline, idle);
	}

	[[nodiscard]] std::uint64_t record_rhi(
		const bench::kind kind, rhi::command_list & list, const workload & work, const std::size_t commands, std::uint64_t & accepted)
	{
		std::uint64_t taken = 0;

		const auto started = azo::read_high_performance_tsc();

		switch (kind)
		{
		case bench::kind::eSetViewport:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(list.set_viewport(work.viewport));
			}

			break;

		case bench::kind::eSetScissor:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(list.set_scissor(work.scissor));
			}

			break;

		case bench::kind::ePushConstants:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(list.push_constants(work.layout,
					rhi::flags<rhi::shader_stage>(rhi::shader_stage::eVertex) | rhi::shader_stage::eFragment,
					0,
					PushConstantBytes,
					work.pushConstants.data()));
			}

			break;

		case bench::kind::eBindDescriptorSet:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(list.bind_descriptor_set(work.layout, 0, work.set));
			}

			break;

		case bench::kind::eSetGraphicsPipeline:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(list.set_graphics_pipeline(work.pipeline));
			}

			break;

		case bench::kind::eDraw:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(list.draw(3, 1, 0, 0));
			}

			break;

		case bench::kind::eDrawIndexed:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(list.draw_indexed(3, 1, 0, 0, 0));
			}

			break;

		case bench::kind::eBarrier:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(list.barriers(rhi::barrier_batch{ .textures = work.holdBarrier }));
			}

			break;
		}

		const auto finished = azo::read_high_performance_tsc();

		accepted = taken;

		return static_cast<std::uint64_t>(azo::elapsed_high_performance_tsc(started, finished).count());
	}

	[[nodiscard]] std::uint64_t record_indirect(
		const bench::kind kind, const indirect_api & block, void * impl, const workload & work, const std::size_t commands, std::uint64_t & accepted)
	{
		const indirect_api * table = &block;
		benchmark::DoNotOptimize(table);
		benchmark::DoNotOptimize(impl);

		std::uint64_t taken = 0;

		const auto started = azo::read_high_performance_tsc();

		switch (kind)
		{
		case bench::kind::eSetViewport:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(table->setViewport(impl, work.viewport, nullptr));
			}

			break;

		case bench::kind::eSetScissor:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(table->setScissor(impl, work.scissor, nullptr));
			}

			break;

		case bench::kind::ePushConstants:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(table->pushConstants(impl,
					work.layout,
					rhi::flags<rhi::shader_stage>(rhi::shader_stage::eVertex) | rhi::shader_stage::eFragment,
					0,
					PushConstantBytes,
					work.pushConstants.data(),
					nullptr));
			}

			break;

		case bench::kind::eBindDescriptorSet:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(table->bindDescriptorSet(impl, work.layout, 0, work.set, {}, nullptr));
			}

			break;

		case bench::kind::eSetGraphicsPipeline:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(table->setGraphicsPipeline(impl, work.pipeline, nullptr));
			}

			break;

		case bench::kind::eDraw:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(table->draw(impl, 3, 1, 0, 0, nullptr));
			}

			break;

		case bench::kind::eDrawIndexed:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(table->drawIndexed(impl, 3, 1, 0, 0, 0, nullptr));
			}

			break;

		case bench::kind::eBarrier:
			for (std::size_t index = 0; index < commands; ++index)
			{
				taken += static_cast<std::uint64_t>(table->barriers(impl, rhi::barrier_batch{ .textures = work.holdBarrier }, nullptr));
			}

			break;
		}

		const auto finished = azo::read_high_performance_tsc();

		accepted = taken;

		return static_cast<std::uint64_t>(azo::elapsed_high_performance_tsc(started, finished).count());
	}

	struct pass_timing final
	{
		std::uint64_t wallNanoseconds	  = 0;
		std::uint64_t rhiNanoseconds	  = 0;
		std::uint64_t indirectNanoseconds = 0;
	};

	[[nodiscard]] bool record_one_pass(::fixture & fixture, const bench::kind kind, const std::size_t commands, pass_timing & timing)
	{
		rhi::error error{};

		const auto started = azo::read_high_performance_tsc();

		if (!fixture.pool.reset(
				rhi::retire_point{
					.timeline = fixture.timeline,
					.value	  = fixture.submitted,
				},
				error))
		{
			bench::report_error("failed to reset the command pool", error);
			return false;
		}

		rhi::command_list list = fixture.pool.allocate("bench.list", error);
		if (!list.is_valid() || !list.begin(error))
		{
			bench::report_error("failed to begin recording", error);
			return false;
		}

		if (!list.barriers(rhi::barrier_batch{ .textures = fixture.toAttachment }, error))
		{
			bench::report_error("failed to move the target to its attachment state", error);
			return false;
		}

		const rhi::begin_rendering_desc rendering
		{
			.colors = fixture.colors,
			.width	= TargetExtent,
			.height = TargetExtent,
		};
		if (bench::needs_rendering_scope(kind) && !list.begin_rendering(rendering, error))
		{
			bench::report_error("failed to open the rendering scope", error);
			return false;
		}

		if ((kind == bench::kind::eDraw || kind == bench::kind::eDrawIndexed) &&
			(!list.set_graphics_pipeline(fixture.work.pipeline, error) || !list.set_index_buffer(fixture.work.scratch, 0, false, error)))
		{
			bench::report_error("failed to bind what a draw needs", error);
			return false;
		}

		std::uint64_t rhiAccepted	   = 0;
		std::uint64_t indirectAccepted = 0;
		timing.rhiNanoseconds		   = record_rhi(kind, list, fixture.work, commands, rhiAccepted);
		timing.indirectNanoseconds	   = record_indirect(kind, bench::indirect_block(), bench::indirect_impl(), fixture.work, commands, indirectAccepted);

		if (rhiAccepted != commands)
		{
			std::println("{} refused a {} under validation {}, so the measurement is not of a recording",
				commands - rhiAccepted,
				bench::kind_name(kind),
				bench::validation_name(fixture.validation));
			return false;
		}

		if (indirectAccepted != commands)
		{
			std::println("the indirect arm did not answer for every call, so a compiler has seen through it");
			return false;
		}

		if (bench::needs_rendering_scope(kind) && !list.end_rendering(error))
		{
			bench::report_error("failed to close the rendering scope", error);
			return false;
		}

		if (!list.end(error))
		{
			bench::report_error("failed to close the command list", error);
			return false;
		}

		++fixture.submitted;
		azo::array<const rhi::command_list *, 1> lists{ &list };
		const azo::array signals
		{
			rhi::timeline_point{
				.timeline = fixture.timeline,
				.value	  = fixture.submitted,
			},
		};
		const rhi::submit_desc submit
		{
			.commandLists = lists,
			.signals	  = signals,
			.debugName	  = "bench.pass",
		};

		if (!fixture.queue.submit(submit, error) || !fixture.queue.wait(fixture.timeline, fixture.submitted, PassTimeoutNanoseconds, error))
		{
			bench::report_error("failed to drain the recorded pass, which a timeout here means nothing finished it inside thirty seconds", error);
			return false;
		}

		const auto finished = azo::read_high_performance_tsc();
		timing.wallNanoseconds = static_cast<std::uint64_t>(azo::elapsed_high_performance_tsc(started, finished).count());

		return true;
	}

} // namespace

int main(int argc, char ** argv)
try
{
	static_cast<void>(azo::initialize_tsc_clocks());
	const azo::rhi::support::TracyLifetime tracyLifetime;

	azo::array<std::string, 2> flagDefaults{ "--benchmark_repetitions=9", "--benchmark_display_aggregates_only=true" };

	azo::vector<char *> args = bench::with_flag_defaults(argc, argv, flagDefaults);

	const std::size_t repetitions = bench::flag_value(args, "--benchmark_repetitions", 1);
	const bool ownMinTime		  = !bench::names_flag(args, "--benchmark_min_time");
	const bool ownValidation	  = !bench::names_option(args, "--validation");

	int argCount = static_cast<int>(args.size());
	benchmark::Initialize(&argCount, args.data(), bench::print_help);

	bench::options options{};
	options.commandCeiling	 = CommandCeiling;
	options.maxSpreadPercent = MaxSpreadPercent;
	options.validation		 = rhi::validation_mode::eOff;
	if (!bench::parse_options(argCount, args.data(), options))
	{
		bench::print_own_options();
		return 2;
	}

	if (options.backend != nullptr && std::string_view(options.backend) != "null")
	{
		std::println("this benchmark measures dispatch against the null backend, so it has nothing to say about {}", options.backend);
		return 2;
	}

	azo::vector<rhi::validation_mode> modes;
	if (ownValidation)
	{
		modes.assign(SweptModes.begin(), SweptModes.end());
	}
	else
	{
		modes.push_back(options.validation);
	}

	azo::vector<fixture> fixtures(modes.size());
	for (std::size_t index = 0; index < modes.size(); ++index)
	{
		if (!create_fixture(fixtures.at(index), modes.at(index)))
		{
			return 1;
		}
	}

	benchmark::AddCustomContext("backend", std::string(fixtures.front().device.get_graphics_api_name()));
	benchmark::AddCustomContext(
		"validation", ownValidation ? std::string("off, light and developer") : std::string(bench::validation_name(options.validation)));
	benchmark::AddCustomContext("spread tolerance", std::to_string(static_cast<int>(options.maxSpreadPercent)) + " percent");

	const auto probeShape = [&fixtures](const std::size_t fixture, const bench::kind kind)
	{
		return [&fixtures, fixture, kind](const std::size_t commands, std::uint64_t & wallNanoseconds, std::uint64_t & timedNanoseconds)
		{
			pass_timing timing{};
			if (!record_one_pass(fixtures.at(fixture), kind, commands, timing))
			{
				return false;
			}

			wallNanoseconds	 = timing.wallNanoseconds;
			timedNanoseconds = timing.rhiNanoseconds;
			return true;
		};
	};

	if (!bench::warm_up(options.warmupMilliseconds, options, probeShape(0, bench::kind::eSetViewport)))
	{
		return 1;
	}

	std::size_t comparable = 0;
	for (const ::fixture & fixture : fixtures)
	{
		for (const bench::kind kind : bench::Kinds)
		{
			comparable += static_cast<std::size_t>(!bench::needs_pipeline(kind) || fixture.gap.empty());
		}
	}

	bool passFailed = false;

	for (std::size_t index = 0; index < fixtures.size(); ++index)
	{
		::fixture & fixture = fixtures.at(index);

		for (const bench::kind kind : bench::Kinds)
		{
			const std::string name =
				std::string("dispatch/") + std::string(bench::validation_name(fixture.validation)) + "/" + std::string(bench::kind_name(kind));

			if (bench::needs_pipeline(kind) && !fixture.gap.empty())
			{
				const std::string_view gap = fixture.gap;
				benchmark::RegisterBenchmark(name,
					[gap](benchmark::State & state)
					{
						state.SkipWithMessage(std::string(gap));
					})
					->UseManualTime()
					->Unit(benchmark::kNanosecond);
				continue;
			}

			const bench::pass_plan plan = bench::plan_passes(options, comparable, repetitions, PreferredMinTimeSeconds, probeShape(index, kind));
			if (plan.commands == 0)
			{
				return 1;
			}

			const std::size_t commandsAPass = plan.commands;

			auto * registered = benchmark::RegisterBenchmark(name,
				[&fixture, &passFailed, kind, commandsAPass](benchmark::State & state)
				{
					if (passFailed)
					{
						state.SkipWithError("an earlier pass failed, see the diagnostic above");
						return;
					}

					state.SetLabel(std::to_string(commandsAPass) + " commands an arm a pass");

					std::uint64_t rhiTotal		= 0;
					std::uint64_t indirectTotal = 0;

					while (state.KeepRunningBatch(static_cast<benchmark::IterationCount>(commandsAPass)))
					{
						pass_timing timing{};
						if (!record_one_pass(fixture, kind, commandsAPass, timing))
						{
							passFailed = true;
							state.SkipWithError("a recorded pass failed, see the diagnostic above");
							return;
						}

						rhiTotal += timing.rhiNanoseconds;
						indirectTotal += timing.indirectNanoseconds;

						state.SetIterationTime(static_cast<double>(timing.rhiNanoseconds) / bench::NanosecondsASecond);
					}

					const auto recorded		= static_cast<double>(state.iterations());
					const double rhiNs		= static_cast<double>(rhiTotal) / recorded;
					const double indirectNs = static_cast<double>(indirectTotal) / recorded;

					state.counters[IndirectCounter] = benchmark::Counter(indirectNs);
					state.counters[DeltaCounter]	= benchmark::Counter(rhiNs - indirectNs);

					if (indirectNs > 0.0)
					{
						state.counters[DeltaShareCounter] = benchmark::Counter((rhiNs - indirectNs) / indirectNs * 100.0);
					}
				});

			registered->UseManualTime()->Unit(benchmark::kNanosecond);

			if (ownMinTime)
			{
				registered->MinTime(plan.minTimeSeconds);
			}
		}
	}

	bench::spread_gate gate{ IndirectCounter };
	benchmark::RunSpecifiedBenchmarks(&gate);
	benchmark::Shutdown();

	std::println();
	std::println("  CPU dispatch only. The backend records nothing, so no number here contains a driver, a GPU or a frame.");
	std::println("  delta_ns is what the RHI adds over one indirect call, which is the floor under the native delta's own figures.");

	for (::fixture & fixture : fixtures)
	{
		destroy_fixture(fixture);
	}

	if (passFailed)
	{
		return 1;
	}

	if (gate.worst_spread_percent() > options.maxSpreadPercent)
	{
		std::println();
		std::println("a shape resolved no better than {:.2f} percent, so this machine cannot see a change smaller than that", gate.worst_spread_percent());
		return 1;
	}

	return 0;
}
catch (const std::exception & failure)
{
	std::fputs(failure.what(), stderr);
	std::fputc('\n', stderr);
	return EXIT_FAILURE;
}
