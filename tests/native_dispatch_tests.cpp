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

#include "__backends/vulkan/internal.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <memory>

namespace
{
	namespace rhi	 = azo::rhi;
	namespace native = azo::rhi::vulkan;

	VkResult g_InjectedResult	  = VK_SUCCESS;
	std::uint32_t g_DispatchCalls = 0;

	VKAPI_ATTR VkResult VKAPI_CALL submit(VkQueue, std::uint32_t, const VkSubmitInfo2 *, VkFence)
	{
		++g_DispatchCalls;

		return g_InjectedResult;
	}

	VKAPI_ATTR VkResult VKAPI_CALL bind_sparse(VkQueue, std::uint32_t, const VkBindSparseInfo *, VkFence)
	{
		++g_DispatchCalls;

		return g_InjectedResult;
	}

	VKAPI_ATTR VkResult VKAPI_CALL wait_idle(VkQueue)
	{
		++g_DispatchCalls;

		return g_InjectedResult;
	}

	VKAPI_ATTR VkResult VKAPI_CALL counter(VkDevice, VkSemaphore, std::uint64_t * value)
	{
		++g_DispatchCalls;
		*value = 7;

		return g_InjectedResult;
	}

	VKAPI_ATTR VkResult VKAPI_CALL wait(VkDevice, const VkSemaphoreWaitInfo *, std::uint64_t)
	{
		++g_DispatchCalls;

		return g_InjectedResult;
	}

	VKAPI_ATTR VkResult VKAPI_CALL Signal(VkDevice, const VkSemaphoreSignalInfo *)
	{
		++g_DispatchCalls;

		return g_InjectedResult;
	}

	VKAPI_ATTR VkResult VKAPI_CALL acquire(VkDevice, VkSwapchainKHR, std::uint64_t, VkSemaphore, VkFence, std::uint32_t * image)
	{
		++g_DispatchCalls;
		*image = 0;

		return g_InjectedResult;
	}

	VKAPI_ATTR VkResult VKAPI_CALL present(VkQueue, const VkPresentInfoKHR *)
	{
		++g_DispatchCalls;

		return g_InjectedResult;
	}

	VKAPI_ATTR VkResult VKAPI_CALL create_buffer(VkDevice, const VkBufferCreateInfo *, const VkAllocationCallbacks *, VkBuffer *)
	{
		++g_DispatchCalls;

		return g_InjectedResult;
	}

	VKAPI_ATTR VkResult VKAPI_CALL allocate_memory(VkDevice, const VkMemoryAllocateInfo *, const VkAllocationCallbacks *, VkDeviceMemory *)
	{
		++g_DispatchCalls;

		return g_InjectedResult;
	}

	VKAPI_ATTR void VKAPI_CALL memory_properties(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties * properties)
	{
		*properties								 = {};
		properties->memoryTypeCount				 = 1;
		properties->memoryTypes[0].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
	}

	class vulkan_dispatch : public testing::Test
	{
	protected:
		native::vulkan_device m_device;
		native::vulkan_queue m_queue;
		native::vulkan_swapchain m_swapchain;
		rhi::timeline_handle m_timeline;

		void SetUp() override
		{
			g_InjectedResult									  = VK_SUCCESS;
			g_DispatchCalls										  = 0;
			m_device.dispatch.vkQueueSubmit2					  = submit;
			m_device.dispatch.vkQueueSubmit2KHR					  = submit;
			m_device.dispatch.vkQueueBindSparse					  = bind_sparse;
			m_device.dispatch.vkQueueWaitIdle					  = wait_idle;
			m_device.dispatch.vkGetSemaphoreCounterValue		  = counter;
			m_device.dispatch.vkWaitSemaphores					  = wait;
			m_device.dispatch.vkSignalSemaphore					  = Signal;
			m_device.dispatch.vkAcquireNextImageKHR				  = acquire;
			m_device.dispatch.vkQueuePresentKHR					  = present;
			m_device.dispatch.vkCreateBuffer					  = create_buffer;
			m_device.dispatch.vkAllocateMemory					  = allocate_memory;
			m_device.dispatch.vkGetPhysicalDeviceMemoryProperties = memory_properties;
			m_device.submitTimelines.push_back(std::make_unique<native::submit_timeline>());
			m_queue.owner			 = &m_device;
			m_queue.submitTimeline	 = 0;
			m_timeline				 = m_device.timelineSlots.store(native::timeline_slot{
				.semaphore = vk::Semaphore(reinterpret_cast<VkSemaphore>(&m_device)),
				.lifetime  = rhi::slot_lifetime::eAdopted,
			});
			m_swapchain.owner		 = &m_device;
			m_swapchain.acquireCount = 1;
			m_swapchain.semaphores.push_back(vk::Semaphore{});
			m_swapchain.backBufferTextures.push_back(rhi::texture_handle{});
		}
	};

	TEST_F(vulkan_dispatch, QueueLossAndNonLossControls)
	{
		for (const VkResult code : { VK_ERROR_DEVICE_LOST, VK_ERROR_INITIALIZATION_FAILED, VK_SUCCESS })
		{
			SCOPED_TRACE(code);
			g_InjectedResult  = code;
			const auto expect = [&](bool success, const rhi::error & error, const char * operation)
			{
				EXPECT_EQ(success, code == VK_SUCCESS);
				EXPECT_EQ(error.code,
					code == VK_SUCCESS			   ? rhi::error_code::eOk
					: code == VK_ERROR_DEVICE_LOST ? rhi::error_code::eDeviceLost
												   : rhi::error_code::eNativeApiError);
				if (code != VK_SUCCESS)
				{
					EXPECT_EQ(error.nativeCode, static_cast<std::int32_t>(code));
					EXPECT_STREQ(error.message, operation);
				}
			};

			rhi::error error{};
			for (const bool core : { true, false })
			{
				m_device.coreVk13	 = core;
				const bool submitted = native::vulkan_queue_submit(&m_queue, {}, &error);
				expect(submitted, error, "vkQueueSubmit2 failed");
			}

			auto success = native::vulkan_queue_bind_sparse(&m_queue, {}, &error);
			expect(success, error, "vkQueueBindSparse failed");
			success = native::vulkan_queue_wait_idle(&m_queue, &error);
			expect(success, error, "vkQueueWaitIdle failed");
			std::uint64_t completed = 99;
			success					= native::vulkan_queue_get_completed_value(&m_queue, m_timeline, &completed, &error);
			expect(success, error, "vkGetSemaphoreCounterValue failed");
			EXPECT_EQ(completed, code == VK_SUCCESS ? 7u : 0u);
			success = native::vulkan_queue_wait(&m_queue, m_timeline, 7, 1000, &error);
			expect(success, error, "vkWaitSemaphores failed");
			success = native::vulkan_queue_signal(&m_queue, m_timeline, 7, &error);
			expect(success, error, "vkSignalSemaphore failed");
		}

		EXPECT_EQ(g_DispatchCalls, 21u);
	}

	TEST_F(vulkan_dispatch, SparseBufferAndHeapAllocationPreserveNativeFailure)
	{
		m_device.caps.sparseTier = rhi::sparse_tier::eBuffers;

		rhi::buffer_desc buffer{};
		buffer.size				  = 4096;
		buffer.usage			  = rhi::buffer_usage::eStorage;
		buffer.allowSparseBinding = true;

		rhi::heap_desc heap{};
		heap.size = 4096;
		for (const VkResult code : { VK_ERROR_DEVICE_LOST, VK_ERROR_OUT_OF_DEVICE_MEMORY, VK_ERROR_OUT_OF_HOST_MEMORY, VK_ERROR_INITIALIZATION_FAILED })
		{
			SCOPED_TRACE(code);
			g_InjectedResult	= code;
			const auto expected = code == VK_ERROR_DEVICE_LOST			  ? rhi::error_code::eDeviceLost
								  : code == VK_ERROR_OUT_OF_DEVICE_MEMORY ? rhi::error_code::eOutOfDeviceMemory
								  : code == VK_ERROR_OUT_OF_HOST_MEMORY	  ? rhi::error_code::eOutOfHostMemory
																		  : rhi::error_code::eNativeApiError;
			rhi::error error{};
			EXPECT_FALSE(native::vulkan_create_buffer(&m_device, buffer, &error).is_valid());
			EXPECT_EQ(error.code, expected);
			EXPECT_EQ(error.nativeCode, static_cast<std::int32_t>(code));
			EXPECT_STREQ(error.message, "vkCreateBuffer failed for a sparse buffer");
			EXPECT_FALSE(native::vulkan_create_heap(&m_device, heap, &error).is_valid());
			EXPECT_EQ(error.code, expected);
			EXPECT_EQ(error.nativeCode, static_cast<std::int32_t>(code));
			EXPECT_STREQ(error.message, "Vulkan heap allocation failed");
		}

		EXPECT_EQ(g_DispatchCalls, 8u);
	}

	TEST_F(vulkan_dispatch, TimelineTimeoutRemainsDistinct)
	{
		g_InjectedResult = VK_TIMEOUT;
		rhi::error error{};
		EXPECT_FALSE(native::vulkan_queue_wait(&m_queue, m_timeline, 7, 0, &error));
		EXPECT_EQ(error.code, rhi::error_code::eTimeout);
		EXPECT_EQ(g_DispatchCalls, 1u);
	}

	TEST_F(vulkan_dispatch, AcquireAndPresentPreserveStatusAndError)
	{
		struct Case
		{
			VkResult code;
			rhi::swapchain_status status;
		};

		for (const auto [code, status] : { Case{ VK_SUCCESS, rhi::swapchain_status::eOk },
				 Case{ VK_SUBOPTIMAL_KHR, rhi::swapchain_status::eSuboptimal },
				 Case{ VK_TIMEOUT, rhi::swapchain_status::eTimeout },
				 Case{ VK_NOT_READY, rhi::swapchain_status::eTimeout },
				 Case{ VK_ERROR_OUT_OF_DATE_KHR, rhi::swapchain_status::eOutOfDate },
				 Case{ VK_ERROR_SURFACE_LOST_KHR, rhi::swapchain_status::eSurfaceLost },
				 Case{ VK_ERROR_INITIALIZATION_FAILED, rhi::swapchain_status::eError },
				 Case{ VK_ERROR_DEVICE_LOST, rhi::swapchain_status::eDeviceLost } })
		{
			SCOPED_TRACE(code);
			g_InjectedResult = code;
			rhi::error error{};
			const auto acquired = native::vulkan_acquire(&m_swapchain, 0, &error);
			EXPECT_EQ(acquired.status, status);
			EXPECT_EQ(acquired.imageAvailable.is_valid(), code == VK_SUCCESS || code == VK_SUBOPTIMAL_KHR);
			const auto expectedError = code == VK_ERROR_DEVICE_LOST				? rhi::error_code::eDeviceLost
									   : code == VK_ERROR_INITIALIZATION_FAILED ? rhi::error_code::eNativeApiError
																				: rhi::error_code::eOk;
			EXPECT_EQ(error.code, expectedError);
			if (expectedError != rhi::error_code::eOk)
			{
				EXPECT_EQ(error.nativeCode, static_cast<std::int32_t>(code));
				EXPECT_STREQ(error.message, "vkAcquireNextImageKHR failed");
			}

			const auto presented = native::vulkan_present(&m_swapchain,
				0,
				rhi::binary_semaphore_handle{
					.index		= native::encode_wsi_semaphore(0, 0),
					.generation = 1,
				},
				&m_queue,
				&error);
			EXPECT_EQ(presented.status, status);
			EXPECT_EQ(error.code, expectedError);
			if (expectedError != rhi::error_code::eOk)
			{
				EXPECT_EQ(error.nativeCode, static_cast<std::int32_t>(code));
				EXPECT_STREQ(error.message, "vkQueuePresentKHR failed");
			}
		}

		EXPECT_EQ(g_DispatchCalls, 16u);
	}

	TEST(VulkanDeviceLoss, NativeAndAllocationFailuresPreserveDeviceLoss)
	{
		for (const auto failure : { &native::fail_native, &native::fail_allocation })
		{
			rhi::error error{};
			EXPECT_FALSE(failure(&error, "allocation probe", vk::Result::eErrorDeviceLost));
			EXPECT_EQ(error.code, rhi::error_code::eDeviceLost);
			EXPECT_EQ(error.nativeCode, static_cast<std::int32_t>(VK_ERROR_DEVICE_LOST));
			EXPECT_STREQ(error.message, "allocation probe");
			EXPECT_FALSE(failure(nullptr, "allocation probe", vk::Result::eErrorDeviceLost));
		}
	}

	TEST(VulkanDeviceLoss, NonLossFailureControls)
	{
		rhi::error error{};
		EXPECT_FALSE(native::fail_native(&error, "native probe", vk::Result::eErrorInitializationFailed));
		EXPECT_EQ(error.code, rhi::error_code::eNativeApiError);
		EXPECT_EQ(error.nativeCode, static_cast<std::int32_t>(VK_ERROR_INITIALIZATION_FAILED));
		EXPECT_FALSE(native::fail_allocation(&error, "allocation probe", vk::Result::eErrorOutOfDeviceMemory));
		EXPECT_EQ(error.code, rhi::error_code::eOutOfDeviceMemory);
		for (const auto failure : { &native::fail_native, &native::fail_allocation })
		{
			for (const auto code : { vk::Result::eErrorOutOfHostMemory, vk::Result::eErrorOutOfDeviceMemory })
			{
				EXPECT_FALSE(failure(&error, "memory probe", code));
				EXPECT_EQ(error.code, code == vk::Result::eErrorOutOfHostMemory ? rhi::error_code::eOutOfHostMemory : rhi::error_code::eOutOfDeviceMemory);
				EXPECT_EQ(error.nativeCode, static_cast<std::int32_t>(code));
				EXPECT_STREQ(error.message, "memory probe");
			}
		}
	}
} // namespace
