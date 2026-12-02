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

#ifndef VULKAN_HPP_NO_EXCEPTIONS
	#define VULKAN_HPP_NO_EXCEPTIONS
#endif
#undef VULKAN_HPP_ASSERT_ON_RESULT
#define VULKAN_HPP_ASSERT_ON_RESULT(expression)

#include "azoth/core/platform/tsc_clock.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/native/vulkan_native.hpp"

#include "native_delta/native/backend_arms.hpp"
#include "shared/options.hpp"
#include "shared/shapes.hpp"

#include <vulkan/vulkan.hpp>

#include <cstddef>
#include <cstdint> // NOLINT
#include <print>
#include <string_view>

namespace rhi = azo::rhi;

namespace bench::native
{

	namespace
	{
		struct arm final
		{
			vk::Device device;
			const vk::detail::DispatchLoaderDynamic * dispatch = nullptr;
			vk::Image image;
			vk::DescriptorSetLayout setLayout;
			vk::DescriptorPool pool;
			vk::DescriptorSet set;
			vk::PipelineLayout layout;

			bool core13 = false;
		};

		arm g_Arm;

		[[nodiscard]] bool prepare_arm(rhi::device device, const workload & work)
		{
			const rhi::result<rhi::vulkan_native_device> native = rhi::get_vulkan_native_device(device);
			if (!native)
			{
				report_error("failed to reach the Vulkan device", native.get_error());
				return false;
			}

			g_Arm.device   = native.value().device;
			g_Arm.dispatch = native.value().dispatch;

			rhi::native_texture<rhi::vulkan_api> image{};
			rhi::error error{};
			if (!device.get_native_texture<rhi::vulkan_api>(work.target, image, error))
			{
				report_error("failed to reach the VkImage behind the target", error);
				return false;
			}

			g_Arm.image = image.image;

			g_Arm.core13 = native.value().physicalDevice.getProperties(*g_Arm.dispatch).apiVersion >= VK_API_VERSION_1_3;

			constexpr vk::DescriptorSetLayoutBinding binding(0, vk::DescriptorType::eStorageBuffer, 1, vk::ShaderStageFlagBits::eAllGraphics);
			vk::DescriptorSetLayoutCreateInfo layoutInfo;
			layoutInfo.setBindings(binding);

			const auto setLayout = g_Arm.device.createDescriptorSetLayout(layoutInfo, nullptr, *g_Arm.dispatch);
			if (setLayout.result != vk::Result::eSuccess)
			{
				std::println("the native arm could not create a VkDescriptorSetLayout");
				return false;
			}

			g_Arm.setLayout = setLayout.value;

			const vk::DescriptorPoolSize poolSize(vk::DescriptorType::eStorageBuffer, 1);
			vk::DescriptorPoolCreateInfo poolInfo;
			poolInfo.maxSets = 1;
			poolInfo.setPoolSizes(poolSize);

			const auto pool = g_Arm.device.createDescriptorPool(poolInfo, nullptr, *g_Arm.dispatch);
			if (pool.result != vk::Result::eSuccess)
			{
				std::println("the native arm could not create a VkDescriptorPool");
				return false;
			}

			g_Arm.pool = pool.value;

			vk::DescriptorSetAllocateInfo allocateInfo;
			allocateInfo.descriptorPool = g_Arm.pool;
			allocateInfo.setSetLayouts(g_Arm.setLayout);

			const auto sets = g_Arm.device.allocateDescriptorSets(allocateInfo, *g_Arm.dispatch);
			if (sets.result != vk::Result::eSuccess || sets.value.empty())
			{
				std::println("the native arm could not allocate a VkDescriptorSet");
				return false;
			}

			g_Arm.set = sets.value.front();

			const vk::PushConstantRange range(vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment, 0, PushConstantBytes);
			vk::PipelineLayoutCreateInfo pipelineLayoutInfo;
			pipelineLayoutInfo.setSetLayouts(g_Arm.setLayout);
			pipelineLayoutInfo.setPushConstantRanges(range);

			const auto layout = g_Arm.device.createPipelineLayout(pipelineLayoutInfo, nullptr, *g_Arm.dispatch);
			if (layout.result != vk::Result::eSuccess)
			{
				std::println("the native arm could not create a VkPipelineLayout");
				return false;
			}

			g_Arm.layout = layout.value;

			return true;
		}

		void release_arm()
		{
			if (!g_Arm.device)
			{
				return;
			}

			if (g_Arm.layout)
			{
				g_Arm.device.destroyPipelineLayout(g_Arm.layout, nullptr, *g_Arm.dispatch);
			}

			if (g_Arm.pool)
			{
				g_Arm.device.destroyDescriptorPool(g_Arm.pool, nullptr, *g_Arm.dispatch);
			}

			if (g_Arm.setLayout)
			{
				g_Arm.device.destroyDescriptorSetLayout(g_Arm.setLayout, nullptr, *g_Arm.dispatch);
			}
		}

		[[nodiscard]] std::uint64_t record_shape(const bench::kind kind, const vk::CommandBuffer buffer, const workload & work, const std::size_t commands)
		{
			const vk::detail::DispatchLoaderDynamic & dispatch = *g_Arm.dispatch;
			const vk::Viewport viewport(
				work.viewport.x, work.viewport.y, work.viewport.width, work.viewport.height, work.viewport.minDepth, work.viewport.maxDepth);
			const vk::Rect2D scissor(vk::Offset2D(work.scissor.x, work.scissor.y), vk::Extent2D(work.scissor.width, work.scissor.height));

			const vk::ImageMemoryBarrier2 imageBarrier(vk::PipelineStageFlagBits2::eColorAttachmentOutput,
				vk::AccessFlagBits2::eColorAttachmentWrite,
				vk::PipelineStageFlagBits2::eColorAttachmentOutput,
				vk::AccessFlagBits2::eColorAttachmentWrite,
				vk::ImageLayout::eColorAttachmentOptimal,
				vk::ImageLayout::eColorAttachmentOptimal,
				VK_QUEUE_FAMILY_IGNORED,
				VK_QUEUE_FAMILY_IGNORED,
				g_Arm.image,
				vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));
			vk::DependencyInfo dependency;
			dependency.setImageMemoryBarriers(imageBarrier);

			const auto started = azo::read_high_performance_tsc();

			switch (kind)
			{
			case bench::kind::eSetViewport:
				for (std::size_t index = 0; index < commands; ++index)
				{
					buffer.setViewport(0, viewport, dispatch);
				}

				break;

			case bench::kind::eSetScissor:
				for (std::size_t index = 0; index < commands; ++index)
				{
					buffer.setScissor(0, scissor, dispatch);
				}

				break;

			case bench::kind::ePushConstants:
				for (std::size_t index = 0; index < commands; ++index)
				{
					buffer.pushConstants(g_Arm.layout,
						vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
						0,
						PushConstantBytes,
						work.pushConstants.data(),
						dispatch);
				}

				break;

			case bench::kind::eBindDescriptorSet:
				for (std::size_t index = 0; index < commands; ++index)
				{
					buffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, g_Arm.layout, 0, g_Arm.set, nullptr, dispatch);
				}

				break;

			case bench::kind::eDraw:
				for (std::size_t index = 0; index < commands; ++index)
				{
					buffer.draw(3, 1, 0, 0, dispatch);
				}

				break;

			case bench::kind::eDrawIndexed:
				for (std::size_t index = 0; index < commands; ++index)
				{
					buffer.drawIndexed(3, 1, 0, 0, 0, dispatch);
				}

				break;

			case bench::kind::eSetGraphicsPipeline: break;

			case bench::kind::eBarrier:
				if (g_Arm.core13)
				{
					for (std::size_t index = 0; index < commands; ++index)
					{
						buffer.pipelineBarrier2(dependency, dispatch);
					}
				}
				else
				{
					for (std::size_t index = 0; index < commands; ++index)
					{
						buffer.pipelineBarrier2KHR(dependency, dispatch);
					}
				}

				break;
			}

			const auto finished = azo::read_high_performance_tsc();

			return static_cast<std::uint64_t>(azo::elapsed_high_performance_tsc(started, finished).count());
		}

	} // namespace

	bool prepare_vulkan(rhi::device device, const workload & work)
	{
		return prepare_arm(device, work);
	}

	void release_vulkan()
	{
		release_arm();
	}

	std::string_view vulkan_gap(const bench::kind kind)
	{
		if (needs_pipeline(kind))
		{
			return "no pipeline: this device takes compiled binaries and the only shader here is Metal source";
		}

		return {};
	}

	bool record_vulkan(const bench::kind kind, rhi::command_list & list, const rhi::native_mutation_desc & mutation, const workload & work,
		const std::size_t commands, std::uint64_t & elapsed)
	{
		rhi::error error{};
		const bool recorded = list.modify_native<rhi::vulkan_api>(mutation,
			[&](const rhi::native::vulkan_command_list_view & view)
			{
				elapsed = record_shape(kind, view.commandBuffer, work, commands);
			},
			error);
		if (!recorded)
		{
			report_error("the native mutation scope was refused", error);
		}

		return recorded;
	}

} // namespace bench::native
