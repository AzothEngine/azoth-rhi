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

#include "conformance/overload_contract.hpp"

#include "azoth/base/pp/discard.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/present/swapchain.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT

namespace azo::rhi::test::oracle
{
	namespace
	{

		template <typename Plain, typename Errored, typename Resulted>
		[[nodiscard]] overload_report probe(const c_string operation, Plain plain, Errored errored, Resulted resulted)
		{
			overload_report report{};
			report.operation = operation;

			report.plainSucceeded = plain();

			rhi::error error{};
			report.erroredSucceeded = errored(error);
			report.erroredCode		= error.code;

			const auto asResult	   = resulted();
			report.resultSucceeded = asResult.has_value();
			report.resultCode	   = asResult.has_value() ? error_code::eOk : asResult.get_error().code;

			return report;
		}

		template <typename Handle>
		[[nodiscard]] bool created_and_released(rhi::device device, Handle handle)
		{
			if (!handle.is_valid())
			{
				return false;
			}

			AZO_DISCARD(device.destroy(handle));

			return true;
		}

	} // namespace

	azo::vector<overload_report> probe_every_overload(rhi::device device)
	{
		azo::vector<overload_report> reports;
		reports.reserve(32);

		const device_caps & caps = device.get_caps();

		reports.push_back(probe("device::create_texture_view",
			[&]
			{
				return device.create_texture_view(texture_handle{}, samples::full_texture_view()).is_valid();
			},
			[&](rhi::error & error)
			{
				return device.create_texture_view(texture_handle{}, samples::full_texture_view(), error).is_valid();
			},
			[&]
			{
				return device.create_texture_view_with_result(texture_handle{}, samples::full_texture_view());
			}));

		reports.push_back(probe("device::map",
			[&]
			{
				return device.map(buffer_handle{}, map_desc{}).data != nullptr;
			},
			[&](rhi::error & error)
			{
				return device.map(buffer_handle{}, map_desc{}, error).data != nullptr;
			},
			[&]
			{
				return device.map_with_result(buffer_handle{}, map_desc{});
			}));

		reports.push_back(probe("device::get_queue",
			[&]
			{
				return device.get_queue(queue_type::eGraphics, device.get_queue_count(queue_type::eGraphics)).is_valid();
			},
			[&](rhi::error & error)
			{
				return device.get_queue(queue_type::eGraphics, device.get_queue_count(queue_type::eGraphics), error).is_valid();
			},
			[&]
			{
				return device.get_queue_with_result(queue_type::eGraphics, device.get_queue_count(queue_type::eGraphics));
			}));

		{
			placed_buffer_desc placed{};
			placed.buffer = samples::storage_buffer();
			reports.push_back(probe("device::create_placed_buffer",
				[&]
				{
					return device.create_placed_buffer(placed).is_valid();
				},
				[&](rhi::error & error)
				{
					return device.create_placed_buffer(placed, error).is_valid();
				},
				[&]
				{
					return device.create_placed_buffer_with_result(placed);
				}));

			placed_texture_desc placedTexture{};
			placedTexture.texture = samples::sampled_texture_2d();
			reports.push_back(probe("device::create_placed_texture",
				[&]
				{
					return device.create_placed_texture(placedTexture).is_valid();
				},
				[&](rhi::error & error)
				{
					return device.create_placed_texture(placedTexture, error).is_valid();
				},
				[&]
				{
					return device.create_placed_texture_with_result(placedTexture);
				}));
		}

		reports.push_back(probe("device::create_buffer",
			[&]
			{
				return created_and_released(device, device.create_buffer(samples::storage_buffer()));
			},
			[&](rhi::error & error)
			{
				return created_and_released(device, device.create_buffer(samples::storage_buffer(), error));
			},
			[&]
			{
				rhi::result<buffer_handle> result = device.create_buffer_with_result(samples::storage_buffer());
				if (result.has_value())
				{
					AZO_DISCARD(created_and_released(device, result.value()));
				}

				return result;
			}));

		reports.push_back(probe("device::create_texture",
			[&]
			{
				return created_and_released(device, device.create_texture(samples::sampled_texture_2d()));
			},
			[&](rhi::error & error)
			{
				return created_and_released(device, device.create_texture(samples::sampled_texture_2d(), error));
			},
			[&]
			{
				rhi::result<texture_handle> result = device.create_texture_with_result(samples::sampled_texture_2d());
				if (result.has_value())
				{
					AZO_DISCARD(created_and_released(device, result.value()));
				}

				return result;
			}));

		reports.push_back(probe("device::create_sampler",
			[&]
			{
				return created_and_released(device, device.create_sampler(samples::linear_sampler()));
			},
			[&](rhi::error & error)
			{
				return created_and_released(device, device.create_sampler(samples::linear_sampler(), error));
			},
			[&]
			{
				rhi::result<sampler_handle> result = device.create_sampler_with_result(samples::linear_sampler());
				if (result.has_value())
				{
					AZO_DISCARD(created_and_released(device, result.value()));
				}

				return result;
			}));

		reports.push_back(probe("device::create_heap",
			[&]
			{
				return created_and_released(device, device.create_heap(samples::gpu_heap()));
			},
			[&](rhi::error & error)
			{
				return created_and_released(device, device.create_heap(samples::gpu_heap(), error));
			},
			[&]
			{
				rhi::result<heap_handle> result = device.create_heap_with_result(samples::gpu_heap());
				if (result.has_value())
				{
					AZO_DISCARD(created_and_released(device, result.value()));
				}

				return result;
			}));

		{
			const samples::uniform_layout layout{};
			reports.push_back(probe("device::create_descriptor_set_layout",
				[&]
				{
					return created_and_released(device, device.create_descriptor_set_layout(layout.desc()));
				},
				[&](rhi::error & error)
				{
					return created_and_released(device, device.create_descriptor_set_layout(layout.desc(), error));
				},
				[&]
				{
					rhi::result<descriptor_set_layout_handle> result = device.create_descriptor_set_layout_with_result(layout.desc());
					if (result.has_value())
					{
						AZO_DISCARD(created_and_released(device, result.value()));
					}

					return result;
				}));

			rhi::error setupError{};
			const descriptor_set_layout_handle setLayout = device.create_descriptor_set_layout(layout.desc(), setupError);
			const samples::simple_pipeline_layout pipelineLayout{ setLayout };
			reports.push_back(probe("device::create_pipeline_layout",
				[&]
				{
					return created_and_released(device, device.create_pipeline_layout(pipelineLayout.desc()));
				},
				[&](rhi::error & error)
				{
					return created_and_released(device, device.create_pipeline_layout(pipelineLayout.desc(), error));
				},
				[&]
				{
					rhi::result<pipeline_layout_handle> result = device.create_pipeline_layout_with_result(pipelineLayout.desc());
					if (result.has_value())
					{
						AZO_DISCARD(created_and_released(device, result.value()));
					}

					return result;
				}));

			AZO_DISCARD(created_and_released(device, setLayout));
		}

		reports.push_back(probe("device::create_timeline",
			[&]
			{
				return created_and_released(device, device.create_timeline(samples::timeline()));
			},
			[&](rhi::error & error)
			{
				return created_and_released(device, device.create_timeline(samples::timeline(), error));
			},
			[&]
			{
				rhi::result<timeline_handle> result = device.create_timeline_with_result(samples::timeline());
				if (result.has_value())
				{
					AZO_DISCARD(created_and_released(device, result.value()));
				}

				return result;
			}));

		reports.push_back(probe("device::create_binary_semaphore",
			[&]
			{
				return created_and_released(device, device.create_binary_semaphore(binary_semaphore_desc{}));
			},
			[&](rhi::error & error)
			{
				return created_and_released(device, device.create_binary_semaphore(binary_semaphore_desc{}, error));
			},
			[&]
			{
				rhi::result<binary_semaphore_handle> result = device.create_binary_semaphore_with_result(binary_semaphore_desc{});
				if (result.has_value())
				{
					AZO_DISCARD(created_and_released(device, result.value()));
				}

				return result;
			}));

		reports.push_back(probe("device::create_query_pool",
			[&]
			{
				return created_and_released(device, device.create_query_pool(samples::timestamp_pool()));
			},
			[&](rhi::error & error)
			{
				return created_and_released(device, device.create_query_pool(samples::timestamp_pool(), error));
			},
			[&]
			{
				rhi::result<query_pool_handle> result = device.create_query_pool_with_result(samples::timestamp_pool());
				if (result.has_value())
				{
					AZO_DISCARD(created_and_released(device, result.value()));
				}

				return result;
			}));

		reports.push_back(probe("device::create_command_pool",
			[&]
			{
				return device.create_command_pool(samples::command_pool()).is_valid();
			},
			[&](rhi::error & error)
			{
				return device.create_command_pool(samples::command_pool(), error).is_valid();
			},
			[&]
			{
				return device.create_command_pool_with_result(samples::command_pool());
			}));

		reports.push_back(probe("device::create_descriptor_arena",
			[&]
			{
				return device.create_descriptor_arena(samples::descriptor_arena()).is_valid();
			},
			[&](rhi::error & error)
			{
				return device.create_descriptor_arena(samples::descriptor_arena(), error).is_valid();
			},
			[&]
			{
				return device.create_descriptor_arena_with_result(samples::descriptor_arena());
			}));

		reports.push_back(probe("device::get_buffer_memory_info",
			[&]
			{
				memory_info out{};
				return device.get_buffer_memory_info(samples::storage_buffer(), out);
			},
			[&](rhi::error & error)
			{
				memory_info out{};
				return device.get_buffer_memory_info(samples::storage_buffer(), out, error);
			},
			[&]
			{
				return device.get_buffer_memory_info_with_result(samples::storage_buffer());
			}));

		reports.push_back(probe("device::get_texture_memory_info",
			[&]
			{
				memory_info out{};
				return device.get_texture_memory_info(samples::sampled_texture_2d(), out);
			},
			[&](rhi::error & error)
			{
				memory_info out{};
				return device.get_texture_memory_info(samples::sampled_texture_2d(), out, error);
			},
			[&]
			{
				return device.get_texture_memory_info_with_result(samples::sampled_texture_2d());
			}));

		reports.push_back(probe("device::query_memory_budget",
			[&]
			{
				memory_budget_info out{};
				return device.query_memory_budget(heap_type::eGpuLocal, out);
			},
			[&](rhi::error & error)
			{
				memory_budget_info out{};
				return device.query_memory_budget(heap_type::eGpuLocal, out, error);
			},
			[&]
			{
				return device.query_memory_budget_with_result(heap_type::eGpuLocal);
			}));

		reports.push_back(probe("device::calibrate_timestamp",
			[&]
			{
				timestamp_calibration out{};
				return device.calibrate_timestamp(queue_type::eGraphics, out);
			},
			[&](rhi::error & error)
			{
				timestamp_calibration out{};
				return device.calibrate_timestamp(queue_type::eGraphics, out, error);
			},
			[&]
			{
				return device.calibrate_timestamp_with_result(queue_type::eGraphics);
			}));

		reports.push_back(probe("device::get_pipeline_cache_data",
			[&]
			{
				pipeline_cache_data out{};
				return device.get_pipeline_cache_data(pipeline_cache_handle{}, out);
			},
			[&](rhi::error & error)
			{
				pipeline_cache_data out{};
				return device.get_pipeline_cache_data(pipeline_cache_handle{}, out, error);
			},
			[&]
			{
				return device.get_pipeline_cache_data_with_result(pipeline_cache_handle{});
			}));

		if (caps.supportsPipelineCache)
		{
			reports.push_back(probe("device::create_pipeline_cache",
				[&]
				{
					return created_and_released(device, device.create_pipeline_cache(pipeline_cache_desc{}));
				},
				[&](rhi::error & error)
				{
					return created_and_released(device, device.create_pipeline_cache(pipeline_cache_desc{}, error));
				},
				[&]
				{
					rhi::result<pipeline_cache_handle> result = device.create_pipeline_cache_with_result(pipeline_cache_desc{});
					if (result.has_value())
					{
						AZO_DISCARD(created_and_released(device, result.value()));
					}

					return result;
				}));
		}

		reports.push_back(probe("device::create_graphics_pipeline",
			[&]
			{
				return created_and_released(device, device.create_graphics_pipeline(graphics_pipeline_desc{}));
			},
			[&](rhi::error & error)
			{
				return created_and_released(device, device.create_graphics_pipeline(graphics_pipeline_desc{}, error));
			},
			[&]
			{
				rhi::result<graphics_pipeline_handle> result = device.create_graphics_pipeline_with_result(graphics_pipeline_desc{});
				if (result.has_value())
				{
					AZO_DISCARD(created_and_released(device, result.value()));
				}

				return result;
			}));

		reports.push_back(probe("device::create_compute_pipeline",
			[&]
			{
				return created_and_released(device, device.create_compute_pipeline(compute_pipeline_desc{}));
			},
			[&](rhi::error & error)
			{
				return created_and_released(device, device.create_compute_pipeline(compute_pipeline_desc{}, error));
			},
			[&]
			{
				rhi::result<compute_pipeline_handle> result = device.create_compute_pipeline_with_result(compute_pipeline_desc{});
				if (result.has_value())
				{
					AZO_DISCARD(created_and_released(device, result.value()));
				}

				return result;
			}));

		reports.push_back(probe("device::create_ray_tracing_pipeline",
			[&]
			{
				return created_and_released(device, device.create_ray_tracing_pipeline(ray_tracing_pipeline_desc{}));
			},
			[&](rhi::error & error)
			{
				return created_and_released(device, device.create_ray_tracing_pipeline(ray_tracing_pipeline_desc{}, error));
			},
			[&]
			{
				rhi::result<ray_tracing_pipeline_handle> result = device.create_ray_tracing_pipeline_with_result(ray_tracing_pipeline_desc{});
				if (result.has_value())
				{
					AZO_DISCARD(created_and_released(device, result.value()));
				}

				return result;
			}));

		reports.push_back(probe("device::create_acceleration_structure",
			[&]
			{
				return created_and_released(device, device.create_acceleration_structure(acceleration_structure_desc{}));
			},
			[&](rhi::error & error)
			{
				return created_and_released(device, device.create_acceleration_structure(acceleration_structure_desc{}, error));
			},
			[&]
			{
				rhi::result<acceleration_structure_handle> result = device.create_acceleration_structure_with_result(acceleration_structure_desc{});
				if (result.has_value())
				{
					AZO_DISCARD(created_and_released(device, result.value()));
				}

				return result;
			}));

		reports.push_back(probe("device::create_swapchain",
			[&]
			{
				return device.create_swapchain(swapchain_desc{}).is_valid();
			},
			[&](rhi::error & error)
			{
				return device.create_swapchain(swapchain_desc{}, error).is_valid();
			},
			[&]
			{
				return device.create_swapchain_with_result(swapchain_desc{});
			}));

		{
			rhi::error error{};
			command_pool pool = device.create_command_pool(samples::command_pool(), error);
			if (pool.is_valid())
			{
				reports.push_back(probe("command_pool::allocate",
					[&]
					{
						return pool.allocate("azoth.rhi.conformance.overloadPlain").is_valid();
					},
					[&](rhi::error & poolError)
					{
						return pool.allocate("azoth.rhi.conformance.overloadErrored", poolError).is_valid();
					},
					[&]
					{
						return pool.allocate_with_result("azoth.rhi.conformance.overloadResult");
					}));
			}

			descriptor_arena arena = device.create_descriptor_arena(samples::descriptor_arena(), error);
			if (arena.is_valid())
			{
				descriptor_set_alloc_desc alloc{};
				reports.push_back(probe("descriptor_arena::allocate",
					[&]
					{
						return arena.allocate(alloc).is_valid();
					},
					[&](rhi::error & arenaError)
					{
						return arena.allocate(alloc, arenaError).is_valid();
					},
					[&]
					{
						return arena.allocate_with_result(alloc);
					}));
			}

			rhi::queue queue = device.get_queue(queue_type::eGraphics, 0, error);
			if (queue.is_valid())
			{
				reports.push_back(probe("queue::get_completed_value",
					[&]
					{
						std::uint64_t out = 0;
						return queue.get_completed_value(timeline_handle{}, out);
					},
					[&](rhi::error & queueError)
					{
						std::uint64_t out = 0;
						return queue.get_completed_value(timeline_handle{}, out, queueError);
					},
					[&]
					{
						return queue.get_completed_value_with_result(timeline_handle{});
					}));
			}
		}

		return reports;
	}

	void check_overloads_agree(rhi::device device)
	{
		const azo::vector<overload_report> reports = probe_every_overload(device);

		ASSERT_GE(reports.size(), MinimumOperationsProbed)
			<< "the overload sweep reached " << reports.size() << " operations, fewer than the " << MinimumOperationsProbed << " every device can be asked";

		for (const overload_report & report : reports)
		{
			SCOPED_TRACE(report.operation);

			EXPECT_EQ(report.erroredSucceeded, report.resultSucceeded) << report.operation << " succeeded through one form and failed through the other";

			EXPECT_EQ(report.erroredCode, report.resultCode)
				<< report.operation << " reported " << error_code_name(report.erroredCode) << " through the error out-parameter form and "
				<< error_code_name(report.resultCode) << " through the result form";

			EXPECT_EQ(report.plainSucceeded, report.erroredSucceeded) << report.operation << " disagreed between the plain form and the error form";

			if (!report.erroredSucceeded)
			{
				EXPECT_NE(report.erroredCode, error_code::eOk) << report.operation << " failed and left error_code::eOk behind";
			}
			else
			{
				EXPECT_EQ(report.erroredCode, error_code::eOk) << report.operation << " succeeded but left a failure code behind";
			}
		}
	}

} // namespace azo::rhi::test::oracle
