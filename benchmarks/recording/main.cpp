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
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "shared/options.hpp"
#include "shared/pass_plan.hpp"
#include "shared/spread_gate.hpp"
#include "tracy_lifetime.hpp"

#include <benchmark/benchmark.h>

#include <algorithm>
#include <cstddef>
#include <cstdint> // NOLINT
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <print>
#include <string>

namespace rhi = azo::rhi;

namespace
{

	constexpr std::size_t CommandsPerBatch = 5;

	constexpr std::uint32_t TargetExtent = 64;

	constexpr std::uint64_t PassTimeoutNanoseconds = 30'000'000'000;

	constexpr std::size_t CommandCeiling = 10'000'000;

	constexpr double PreferredMinTimeSeconds = 0.5;

	constexpr double MaxSpreadPercent = 2.0;

	[[nodiscard]] std::uint64_t record_pass(rhi::command_list & list, const std::size_t batches, std::uint64_t & accepted)
	{
		const rhi::viewport viewport
		{
			.width	= static_cast<float>(TargetExtent),
			.height = static_cast<float>(TargetExtent),
		};

		const rhi::rect_2d scissor
		{
			.width	= TargetExtent,
			.height = TargetExtent,
		};

		std::uint64_t taken = 0;

		const auto started = azo::read_high_performance_tsc();

		for (std::size_t batch = 0; batch < batches; ++batch)
		{
			taken += static_cast<std::uint64_t>(list.set_viewport(viewport));
			taken += static_cast<std::uint64_t>(list.set_scissor(scissor));
			taken += static_cast<std::uint64_t>(list.set_blend_constants(0.0f, 0.0f, 0.0f, 1.0f));
			taken += static_cast<std::uint64_t>(list.set_stencil_reference(static_cast<std::uint32_t>(batch)));
			taken += static_cast<std::uint64_t>(list.set_depth_bias(0.0f, 0.0f, 0.0f));
		}

		const auto finished = azo::read_high_performance_tsc();

		accepted = taken;

		return static_cast<std::uint64_t>(azo::elapsed_high_performance_tsc(started, finished).count());
	}

} // namespace

int main(int argc, char ** argv)
try
{
	static_cast<void>(azo::initialize_tsc_clocks());
	const azo::rhi::support::TracyLifetime tracyLifetime;

	azo::array<std::string, 1> flagDefaults{ "--benchmark_repetitions=9" };

	azo::vector<char *> args = bench::with_flag_defaults(argc, argv, flagDefaults);

	const std::size_t repetitions = bench::flag_value(args, "--benchmark_repetitions", 1);
	const bool ownMinTime		  = !bench::names_flag(args, "--benchmark_min_time");

	int argCount = static_cast<int>(args.size());
	benchmark::Initialize(&argCount, args.data(), bench::print_help);

	bench::options options{};
	options.commandCeiling	 = CommandCeiling;
	options.maxSpreadPercent = MaxSpreadPercent;
	options.validation		 = rhi::validation_mode::eReleaseLight;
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
	deviceDesc.debugName		= "bench.recording";

	const rhi::result<rhi::unique_device> device = backends.create_device(deviceDesc);
	if (!device)
	{
		bench::report_error("failed to create a device", device.get_error());
		return 1;
	}

	rhi::device dev = device.value().get();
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

	const rhi::texture_handle target	= dev.create_texture(targetDesc, error);
	const rhi::texture_view_handle view = dev.create_texture_view(target, rhi::texture_view_desc{ .debugName = "bench.colorTargetView" }, error);
	const rhi::timeline_handle timeline = dev.create_timeline(rhi::timeline_desc{ .debugName = "bench.timeline" }, error);
	rhi::queue queue					= dev.get_queue(rhi::queue_type::eGraphics, 0, error);
	rhi::command_pool pool				= dev.create_command_pool(rhi::command_pool_desc{ .debugName = "bench.pool" }, error);
	if (!target.is_valid() || !view.is_valid() || !timeline.is_valid() || !queue.is_valid() || !pool.is_valid())
	{
		bench::report_error("failed to create the recording resources", error);
		return 1;
	}

	const azo::array toAttachment
	{
		rhi::texture_barrier{
			.texture = target,
			.before	 = { .use = rhi::resource_use::eDiscard },
			.after	 = {
				.use	= rhi::resource_use::eColorTarget,
				.stages = rhi::stage::eColorOutput,
			},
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

	std::uint64_t submitted = 0;

	const auto onePass = [&](const std::size_t commands, std::uint64_t & wallNanoseconds, std::uint64_t & timedNanoseconds) -> bool
	{
		const std::size_t batches = std::max<std::size_t>(commands / CommandsPerBatch, 1);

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

		if (!list.barriers(rhi::barrier_batch{ .textures = toAttachment }, error) || !list.begin_rendering(rendering, error))
		{
			bench::report_error("failed to open the rendering scope", error);
			return false;
		}

		std::uint64_t accepted = 0;
		timedNanoseconds	   = record_pass(list, batches, accepted);
		if (accepted != batches * CommandsPerBatch)
		{
			std::println("a recorded command was refused, so the measurement is not of a full pass");
			return false;
		}

		if (!list.end_rendering(error) || !list.end(error))
		{
			bench::report_error("failed to close the rendering scope", error);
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

	if (!bench::warm_up(options.warmupMilliseconds, options, onePass))
	{
		return 1;
	}

	const bench::pass_plan plan = bench::plan_passes(options, 1, repetitions, PreferredMinTimeSeconds, onePass);
	if (plan.commands == 0)
	{
		return 1;
	}

	const std::size_t commandsAPass = std::max<std::size_t>(plan.commands / CommandsPerBatch, 1) * CommandsPerBatch;

	benchmark::AddCustomContext("backend", std::string(dev.get_graphics_api_name()));
	benchmark::AddCustomContext("validation", std::string(bench::validation_name(options.validation)));
	benchmark::AddCustomContext("commands a pass", std::to_string(commandsAPass));
	benchmark::AddCustomContext("spread tolerance", std::to_string(static_cast<int>(options.maxSpreadPercent)) + " percent");

	bool passFailed = false;

	auto * registered = benchmark::RegisterBenchmark("recording/dynamic_state",
		[&](benchmark::State & state)
		{
			while (state.KeepRunningBatch(static_cast<benchmark::IterationCount>(commandsAPass)))
			{
				std::uint64_t wallNanoseconds  = 0;
				std::uint64_t timedNanoseconds = 0;
				if (!onePass(commandsAPass, wallNanoseconds, timedNanoseconds))
				{
					passFailed = true;
					state.SkipWithError("a recorded pass failed, see the diagnostic above");
					return;
				}

				state.SetIterationTime(static_cast<double>(timedNanoseconds) / bench::NanosecondsASecond);
			}
		});

	registered->UseManualTime()->Unit(benchmark::kNanosecond);

	if (ownMinTime)
	{
		registered->MinTime(plan.minTimeSeconds);
	}

	bench::spread_gate gate;
	benchmark::RunSpecifiedBenchmarks(&gate);
	benchmark::Shutdown();

	const rhi::destroy_desc idle{ .policy = rhi::destroy_policy::eRequireAlreadyIdle };
	dev.destroy(view, idle, &error);
	dev.destroy(target, idle, &error);
	dev.destroy(timeline, idle, &error);

	if (passFailed)
	{
		return 1;
	}

	if (gate.worst_spread_percent() > options.maxSpreadPercent)
	{
		std::println();
		std::println("this machine resolves no better than {:.2f} percent, so it cannot see a {:.0f} percent change",
			gate.worst_spread_percent(),
			options.maxSpreadPercent);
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
