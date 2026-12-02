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

#include "native_delta/native/arms.hpp"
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

namespace rhi = azo::rhi;

using bench::kind;
using bench::MetalSource;
using bench::PushConstantBytes;
using bench::ScratchBufferBytes;
using bench::TargetExtent;
using bench::workload;

namespace
{

	constexpr std::uint64_t PassTimeoutNanoseconds = 30'000'000'000;

	constexpr const char * NativeCounter	 = "native_ns";
	constexpr const char * DeltaCounter		 = "delta_ns";
	constexpr const char * DeltaShareCounter = "delta_pct";

	constexpr std::size_t CommandCeiling = 2'000'000;

	constexpr double PreferredMinTimeSeconds = 0.1;

	constexpr double MaxSpreadPercent = 4.0;

	[[nodiscard]] std::uint64_t record_rhi(
		const bench::kind kind, rhi::command_list & list, const workload & work, const std::size_t commands, std::uint64_t & sink)
	{
		std::uint64_t accepted = 0;

		const auto started = azo::read_high_performance_tsc();

		switch (kind)
		{
		case bench::kind::eSetViewport:
			for (std::size_t index = 0; index < commands; ++index)
			{
				accepted += static_cast<std::uint64_t>(list.set_viewport(work.viewport));
			}

			break;

		case bench::kind::eSetScissor:
			for (std::size_t index = 0; index < commands; ++index)
			{
				accepted += static_cast<std::uint64_t>(list.set_scissor(work.scissor));
			}

			break;

		case bench::kind::ePushConstants:
			for (std::size_t index = 0; index < commands; ++index)
			{
				accepted += static_cast<std::uint64_t>(list.push_constants(work.layout,
					rhi::flags<rhi::shader_stage>(rhi::shader_stage::eVertex) | rhi::shader_stage::eFragment,
					0,
					PushConstantBytes,
					work.pushConstants.data()));
			}

			break;

		case bench::kind::eBindDescriptorSet:
			for (std::size_t index = 0; index < commands; ++index)
			{
				accepted += static_cast<std::uint64_t>(list.bind_descriptor_set(work.layout, 0, work.set));
			}

			break;

		case bench::kind::eSetGraphicsPipeline:
			for (std::size_t index = 0; index < commands; ++index)
			{
				accepted += static_cast<std::uint64_t>(list.set_graphics_pipeline(work.pipeline));
			}

			break;

		case bench::kind::eDraw:
			for (std::size_t index = 0; index < commands; ++index)
			{
				accepted += static_cast<std::uint64_t>(list.draw(3, 1, 0, 0));
			}

			break;

		case bench::kind::eDrawIndexed:
			for (std::size_t index = 0; index < commands; ++index)
			{
				accepted += static_cast<std::uint64_t>(list.draw_indexed(3, 1, 0, 0, 0));
			}

			break;

		case bench::kind::eBarrier:
			for (std::size_t index = 0; index < commands; ++index)
			{
				accepted += static_cast<std::uint64_t>(list.barriers(rhi::barrier_batch{ .textures = work.holdBarrier }));
			}

			break;
		}

		const auto finished = azo::read_high_performance_tsc();

		sink += accepted;

		return static_cast<std::uint64_t>(azo::elapsed_high_performance_tsc(started, finished).count());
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

	int argCount = static_cast<int>(args.size());
	benchmark::Initialize(&argCount, args.data(), bench::print_help);

	bench::options options{};
	options.commandCeiling	 = CommandCeiling;
	options.maxSpreadPercent = MaxSpreadPercent;

	options.validation = rhi::validation_mode::eOff;
	if (!bench::parse_options(argCount, args.data(), options))
	{
		bench::print_own_options();
		return 2;
	}

	rhi::backend_selection backends{ rhi::backend_preference{ .requested = options.backend } };
	if (options.backend != nullptr && !backends.honored_request())
	{
		std::println("this build has no {} backend", options.backend);
		return 1;
	}

	rhi::device_desc deviceDesc{};
	deviceDesc.validation		= options.validation;
	deviceDesc.requireSwapchain = false;
	deviceDesc.debugName		= "bench.nativeDelta";

	const rhi::result<rhi::unique_device> device = backends.create_device(deviceDesc);
	if (!device)
	{
		bench::report_error("failed to create a device", device.get_error());
		return 1;
	}

	rhi::device dev = device.value().get();
	rhi::error error{};

	workload work{};

	const rhi::texture_desc targetDesc
	{
		.type	   = rhi::texture_type::eTex2D,
		.format	   = rhi::format::eRGBA8UNorm,
		.width	   = TargetExtent,
		.height	   = TargetExtent,
		.usage	   = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eColorAttachment),
		.debugName = "bench.colorTarget",
	};

	work.target							= dev.create_texture(targetDesc, error);
	const rhi::texture_view_handle view = dev.create_texture_view(work.target, rhi::texture_view_desc{ .debugName = "bench.colorTargetView" }, error);
	const rhi::timeline_handle timeline = dev.create_timeline(rhi::timeline_desc{ .debugName = "bench.timeline" }, error);
	rhi::queue queue					= dev.get_queue(rhi::queue_type::eGraphics, 0, error);
	rhi::command_pool pool				= dev.create_command_pool(rhi::command_pool_desc{ .debugName = "bench.pool" }, error);
	if (!work.target.is_valid() || !view.is_valid() || !timeline.is_valid() || !queue.is_valid() || !pool.is_valid())
	{
		bench::report_error("failed to create the recording resources", error);
		return 1;
	}

	const rhi::buffer_desc scratchDesc
	{
		.size	   = ScratchBufferBytes,
		.usage	   = rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage) | rhi::buffer_usage::eIndex,
		.debugName = "bench.scratch",
	};
	work.scratch = dev.create_buffer(scratchDesc, error);

	const azo::array bindings
	{
		rhi::descriptor_binding{
			.binding = 0,
			.type	 = rhi::descriptor_type::eStorageBuffer,
			.count	 = 1,
			.stages	 = rhi::flags<rhi::shader_stage>(rhi::shader_stage::eVertex) | rhi::shader_stage::eFragment,
		},
	};
	const rhi::descriptor_set_layout_handle setLayout = dev.create_descriptor_set_layout(
		rhi::descriptor_set_layout_desc{
			.bindings  = bindings,
			.debugName = "bench.setLayout",
		},
		error);

	const azo::array setLayouts{ setLayout };
	const azo::array pushRanges
	{
		rhi::push_constant_range{
			.stages = rhi::flags<rhi::shader_stage>(rhi::shader_stage::eVertex) | rhi::shader_stage::eFragment,
			.offset = 0,
			.size	= PushConstantBytes,
		},
	};
	work.layout = dev.create_pipeline_layout(
		rhi::pipeline_layout_desc{
			.sets		   = setLayouts,
			.pushConstants = pushRanges,
			.debugName	   = "bench.pipelineLayout",
		},
		error);

	rhi::descriptor_arena arena = dev.create_descriptor_arena(
		rhi::descriptor_arena_desc{
			.type			= rhi::descriptor_arena_type::ePersistent,
			.maxSets		= 1,
			.maxDescriptors = 1,
			.debugName		= "bench.arena",
		},
		error);
	if (!work.scratch.is_valid() || !setLayout.is_valid() || !work.layout.is_valid() || !arena.is_valid())
	{
		bench::report_error("failed to create the binding resources", error);
		return 1;
	}

	work.set = arena.allocate(
		rhi::descriptor_set_alloc_desc{
			.layout	   = setLayout,
			.debugName = "bench.set",
		},
		error);
	if (!work.set.is_valid())
	{
		bench::report_error("failed to allocate the descriptor set", error);
		return 1;
	}

	const azo::array writes
	{
		rhi::descriptor_write_buffer{
			.set	 = work.set,
			.binding = 0,
			.type	 = rhi::descriptor_type::eStorageBuffer,
			.buffer	 = work.scratch,
		},
	};
	if (!dev.update_descriptors(writes, error))
	{
		bench::report_error("failed to write the descriptor set", error);
		return 1;
	}

	const rhi::device_caps & caps = dev.get_caps();
	if (caps.supportsShaderSource && caps.shaderBinaryFormat == rhi::shader_binary_format::eBackendNative)
	{
		const azo::array shaders
		{
			rhi::shader_binary{
				.stage		= rhi::shader_stage::eVertex,
				.format		= rhi::shader_binary_format::eBackendNative,
				.data		= MetalSource.data(),
				.size		= MetalSource.size(),
				.entryPoint = "vertexMain",
				.isSource	= true,
			},
			rhi::shader_binary{
				.stage		= rhi::shader_stage::eFragment,
				.format		= rhi::shader_binary_format::eBackendNative,
				.data		= MetalSource.data(),
				.size		= MetalSource.size(),
				.entryPoint = "fragmentMain",
				.isSource	= true,
			},
		};

		const rhi::vertex_input_desc vertexInput{};
		rhi::graphics_pipeline_desc pipelineDesc{};
		pipelineDesc.layout							 = work.layout;
		pipelineDesc.shaders						 = shaders;
		pipelineDesc.vertexInput					 = &vertexInput;
		pipelineDesc.raster.cullMode				 = rhi::cull_mode::eNone;
		pipelineDesc.renderTarget.colorFormats.at(0) = rhi::format::eRGBA8UNorm;
		pipelineDesc.renderTarget.colorFormatCount	 = 1;
		pipelineDesc.blend.attachmentCount			 = 1;
		pipelineDesc.dynamicStates					 = rhi::flags<rhi::dynamic_state>(rhi::dynamic_state::eViewport) | rhi::dynamic_state::eScissor;
		pipelineDesc.debugName						 = "bench.pipeline";

		work.pipeline = dev.create_graphics_pipeline(pipelineDesc, error);
		if (!work.pipeline.is_valid())
		{
			bench::report_error("failed to create the pipeline the draws are recorded against", error);
			return 1;
		}
	}

	if (!bench::native::prepare(dev, work))
	{
		std::println("no native arm for {}, so there is nothing to compare against", dev.get_graphics_api_name());
		return 0;
	}

	const azo::array toAttachment
	{
		rhi::texture_barrier{
			.texture = work.target,
			.before	 = { .use = rhi::resource_use::eDiscard },
			.after	 = {
				.use	= rhi::resource_use::eColorTarget,
				.stages = rhi::stage::eColorOutput,
			},
		},
	};
	work.holdBarrier.at(0) = rhi::texture_barrier{
		.texture = work.target,
		.before	 = {
			.use	= rhi::resource_use::eColorTarget,
			.stages = rhi::stage::eColorOutput,
		},
		.after = {
			.use	= rhi::resource_use::eColorTarget,
			.stages = rhi::stage::eColorOutput,
		},
	};

	const azo::array colors
	{
		rhi::rendering_attachment{
			.view  = view,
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
		},
	};
	const rhi::begin_rendering_desc rendering
	{
		.colors = colors,
		.width	= TargetExtent,
		.height = TargetExtent,
	};

	benchmark::AddCustomContext("backend", std::string(dev.get_graphics_api_name()));
	benchmark::AddCustomContext("validation", std::string(bench::validation_name(options.validation)));
	benchmark::AddCustomContext("spread tolerance", std::to_string(static_cast<int>(options.maxSpreadPercent)) + " percent");

	std::uint64_t sink		= 0;
	std::uint64_t submitted = 0;

	const auto onePass = [&](const bench::kind kind,
							 const std::size_t commands,
							 std::uint64_t & wallNanoseconds,
							 std::uint64_t & rhiNanoseconds,
							 std::uint64_t & nativeNanoseconds) -> bool
	{
		const auto started = azo::read_high_performance_tsc();

		if (!pool.reset(
				rhi::retire_point{
					.timeline = timeline,
					.value	  = submitted,
				},
				error))
		{
			bench::report_error("failed to reset the command pool", error);
			return false;
		}

		rhi::command_list list = pool.allocate("bench.list", error);
		if (!list.is_valid() || !list.begin(error))
		{
			bench::report_error("failed to begin recording", error);
			return false;
		}

		if (!list.barriers(rhi::barrier_batch{ .textures = toAttachment }, error))
		{
			bench::report_error("failed to move the target to its attachment state", error);
			return false;
		}

		if (bench::needs_rendering_scope(kind) && !list.begin_rendering(rendering, error))
		{
			bench::report_error("failed to open the rendering scope", error);
			return false;
		}

		if ((kind == bench::kind::eDraw || kind == bench::kind::eDrawIndexed) &&
			(!list.set_graphics_pipeline(work.pipeline, error) || !list.set_index_buffer(work.scratch, 0, false, error)))
		{
			bench::report_error("failed to bind what a draw needs", error);
			return false;
		}

		rhiNanoseconds = record_rhi(kind, list, work, commands, sink);

		if (!bench::native::record(kind, list, work, commands, nativeNanoseconds))
		{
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

		++submitted;
		azo::array<const rhi::command_list *, 1> lists{ &list };
		const azo::array signals
		{
			rhi::timeline_point{
				.timeline = timeline,
				.value	  = submitted,
			},
		};
		const rhi::submit_desc submit
		{
			.commandLists = lists,
			.signals	  = signals,
			.debugName	  = "bench.pass",
		};

		if (!queue.submit(submit, error) || !queue.wait(timeline, submitted, PassTimeoutNanoseconds, error))
		{
			bench::report_error("failed to drain the recorded pass, which a timeout here means the GPU did not finish it inside thirty seconds", error);
			return false;
		}

		const auto finished = azo::read_high_performance_tsc();
		wallNanoseconds = static_cast<std::uint64_t>(azo::elapsed_high_performance_tsc(started, finished).count());
		return true;
	};

	const auto probeShape = [&](const bench::kind kind)
	{
		return [&, kind](const std::size_t commands, std::uint64_t & wallNanoseconds, std::uint64_t & timedNanoseconds)
		{
			std::uint64_t nativeNanoseconds = 0;
			return onePass(kind, commands, wallNanoseconds, timedNanoseconds, nativeNanoseconds);
		};
	};

	if (!bench::warm_up(options.warmupMilliseconds, options, probeShape(bench::kind::eSetViewport)))
	{
		return 1;
	}

	std::size_t comparable = 0;
	for (const bench::kind kind : bench::Kinds)
	{
		comparable += static_cast<std::size_t>(bench::native::gap(kind).empty());
	}

	bool passFailed = false;

	for (const bench::kind kind : bench::Kinds)
	{
		const std::string name = std::string("native_delta/") + std::string(bench::kind_name(kind));

		if (const std::string_view gap = bench::native::gap(kind); !gap.empty())
		{
			benchmark::RegisterBenchmark(name,
				[gap](benchmark::State & state)
				{
					state.SkipWithMessage(std::string(gap));
				})
				->UseManualTime()
				->Unit(benchmark::kNanosecond);
			continue;
		}

		const bench::pass_plan plan = bench::plan_passes(options, comparable, repetitions, PreferredMinTimeSeconds, probeShape(kind));
		if (plan.commands == 0)
		{
			return 1;
		}

		const std::size_t commandsAPass = plan.commands;

		auto * registered = benchmark::RegisterBenchmark(name,
			[&, kind, commandsAPass](benchmark::State & state)
			{
				if (passFailed)
				{
					state.SkipWithError("an earlier pass failed, see the diagnostic above");
					return;
				}

				state.SetLabel(std::to_string(commandsAPass) + " commands an arm a pass");

				const std::uint64_t acceptedBefore = sink;

				std::uint64_t rhiTotal	  = 0;
				std::uint64_t nativeTotal = 0;

				while (state.KeepRunningBatch(static_cast<benchmark::IterationCount>(commandsAPass)))
				{
					std::uint64_t wallNanoseconds	= 0;
					std::uint64_t rhiNanoseconds	= 0;
					std::uint64_t nativeNanoseconds = 0;
					if (!onePass(kind, commandsAPass, wallNanoseconds, rhiNanoseconds, nativeNanoseconds))
					{
						passFailed = true;
						state.SkipWithError("a recorded pass failed, see the diagnostic above");
						return;
					}

					rhiTotal += rhiNanoseconds;
					nativeTotal += nativeNanoseconds;

					state.SetIterationTime(static_cast<double>(rhiNanoseconds) / bench::NanosecondsASecond);
				}

				if (sink == acceptedBefore)
				{
					passFailed = true;
					state.SkipWithError("no recorded command was accepted, so the measurement is not of a recording");
					return;
				}

				const auto recorded	  = static_cast<double>(state.iterations());
				const double rhiNs	  = static_cast<double>(rhiTotal) / recorded;
				const double nativeNs = static_cast<double>(nativeTotal) / recorded;

				state.counters[NativeCounter] = benchmark::Counter(nativeNs);
				state.counters[DeltaCounter]  = benchmark::Counter(rhiNs - nativeNs);

				if (!bench::native::records_nothing(kind))
				{
					state.counters[DeltaShareCounter] = benchmark::Counter((rhiNs - nativeNs) / nativeNs * 100.0);
				}
			});

		registered->UseManualTime()->Unit(benchmark::kNanosecond);

		if (ownMinTime)
		{
			registered->MinTime(plan.minTimeSeconds);
		}
	}

	bench::spread_gate gate{ NativeCounter };
	benchmark::RunSpecifiedBenchmarks(&gate);
	benchmark::Shutdown();

	std::println();
	std::println("  CPU recording only. No GPU time, no submission, no presentation, and no frame time is in any number here.");
	std::println("  Both arms record into one command list on one device, so the delta is the RHI's dispatch and translation and nothing else.");

	bench::native::release();

	constexpr rhi::destroy_desc idle{ .policy = rhi::destroy_policy::eRequireAlreadyIdle };
	if (work.pipeline.is_valid())
	{
		dev.destroy(work.pipeline, idle, &error);
	}

	dev.destroy(work.layout, idle, &error);
	dev.destroy(setLayout, idle, &error);
	dev.destroy(work.scratch, idle, &error);
	dev.destroy(view, idle, &error);
	dev.destroy(work.target, idle, &error);
	dev.destroy(timeline, idle, &error);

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
