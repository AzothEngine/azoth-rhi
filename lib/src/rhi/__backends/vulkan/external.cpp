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

#include "azoth/rhi/core/external.hpp"

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/blocks/device.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/__detail/resource_record.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/scope_exit.hpp"

#include "__backends/vulkan/internal.hpp"
#include "__backends/vulkan/swapchain_bundle.hpp"
#include "vulkan/vulkan.hpp"

#include <vulkan/vulkan_core.h>

#include <bit>
#include <cstdint>
#include <optional>

#ifndef _WIN32
	#include <unistd.h>
#endif

namespace azo::rhi::vulkan
{
	namespace
	{
		enum class transport : std::uint8_t
		{
			eNone,
			eFd,
			eWin32,
		};

		[[nodiscard]] transport transport_of(const external_handle_type type) AZO_NOEXCEPT
		{
			switch (type)
			{
			case external_handle_type::eOpaqueFd:
			case external_handle_type::eDmaBuf:			  return transport::eFd;
			case external_handle_type::eOpaqueWin32:
			case external_handle_type::eOpaqueWin32Kmt:
			case external_handle_type::eD3D12Resource:
			case external_handle_type::eD3D12Heap:
			case external_handle_type::eD3D12Fence:		  return transport::eWin32;
			case external_handle_type::eMtlSharedEvent:
			case external_handle_type::eMtlSharedTexture: break;
			}

			return transport::eNone;
		}

		constexpr const char * Undeclared = "export of a handle type this object was not created exportable to";
		constexpr const char * NoTransport =
			"this device has no external transport for that handle type, which the adapter query answers before an object is created with it";

		[[nodiscard]] int duplicate_for_import(const int fd) AZO_NOEXCEPT
		{
#ifdef _WIN32
			return fd;
#else
			return fd < 0 ? -1 : dup(fd);
#endif
		}

		void release_unconsumed(const int fd) AZO_NOEXCEPT
		{
#ifndef _WIN32
			if (fd >= 0)
			{
				AZO_DISCARD(close(fd));
			}
#else
			AZO_DISCARD(fd);
#endif
		}

		[[nodiscard]] bool export_memory(vulkan_device * device, const vk::DeviceMemory memory, const rhi::flags<external_handle_type> declared,
			const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.exportMemory");
			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "external export needs somewhere to write the handle");
			}

			*out = {};

			if (!declared.contains(type))
			{
				return fail(error, error_code::eInvalidArgument, Undeclared);
			}

			const std::optional<vk::ExternalMemoryHandleTypeFlagBits> bit = map_memory_handle_type(type);
			if (!bit)
			{
				return fail(error, error_code::eUnsupportedFeature, "that handle type carries no Vulkan memory");
			}

			switch (transport_of(type))
			{
			case transport::eFd:
			{
				if (!device->externalMemoryFd)
				{
					return fail(error, error_code::eUnsupportedFeature, NoTransport);
				}

				const auto got = device->device.getMemoryFdKHR(vk::MemoryGetFdInfoKHR(memory, *bit), device->dispatch);
				if (got.result != vk::Result::eSuccess)
				{
					return fail_native(error, "vkGetMemoryFdKHR failed", got.result);
				}

				*out = external_handle{
					.type = type,
					.fd	  = got.value,
				};

				return succeed(error);
			}

			case transport::eWin32:
#ifdef VK_USE_PLATFORM_WIN32_KHR
			{
				if (!device->externalMemoryWin32)
				{
					return fail(error, error_code::eUnsupportedFeature, NoTransport);
				}

				const auto got = device->device.getMemoryWin32HandleKHR(vk::MemoryGetWin32HandleInfoKHR(memory, *bit), device->dispatch);
				if (got.result != vk::Result::eSuccess)
				{
					return fail_native(error, "vkGetMemoryWin32HandleKHR failed", got.result);
				}

				*out = external_handle{
					.type	= type,
					.handle = got.value,
				};

				return succeed(error);
			}
#else
				break;
#endif

			case transport::eNone: break;
			}

			return fail(error, error_code::eUnsupportedFeature, NoTransport);
		}

		[[nodiscard]] bool export_semaphore(vulkan_device * device, const vk::Semaphore semaphore, const rhi::flags<external_handle_type> declared,
			const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.exportSemaphore");
			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "external export needs somewhere to write the handle");
			}

			*out = {};

			if (!declared.contains(type))
			{
				return fail(error, error_code::eInvalidArgument, Undeclared);
			}

			const std::optional<vk::ExternalSemaphoreHandleTypeFlagBits> bit = map_semaphore_handle_type(type);
			if (!bit)
			{
				return fail(error, error_code::eUnsupportedFeature, "that handle type carries no Vulkan semaphore");
			}

			switch (transport_of(type))
			{
			case transport::eFd:
			{
				if (!device->externalSemaphoreFd)
				{
					return fail(error, error_code::eUnsupportedFeature, NoTransport);
				}

				const auto got = device->device.getSemaphoreFdKHR(vk::SemaphoreGetFdInfoKHR(semaphore, *bit), device->dispatch);
				if (got.result != vk::Result::eSuccess)
				{
					return fail_native(error, "vkGetSemaphoreFdKHR failed", got.result);
				}

				*out = external_handle{
					.type = type,
					.fd	  = got.value,
				};

				return succeed(error);
			}

			case transport::eWin32:
#ifdef VK_USE_PLATFORM_WIN32_KHR
			{
				if (!device->externalSemaphoreWin32)
				{
					return fail(error, error_code::eUnsupportedFeature, NoTransport);
				}

				const auto got = device->device.getSemaphoreWin32HandleKHR(vk::SemaphoreGetWin32HandleInfoKHR(semaphore, *bit), device->dispatch);
				if (got.result != vk::Result::eSuccess)
				{
					return fail_native(error, "vkGetSemaphoreWin32HandleKHR failed", got.result);
				}

				*out = external_handle{
					.type	= type,
					.handle = got.value,
				};

				return succeed(error);
			}
#else
				break;
#endif

			case transport::eNone: break;
			}

			return fail(error, error_code::eUnsupportedFeature, NoTransport);
		}

		[[nodiscard]] const char * import_failure(const VkResult result) AZO_NOEXCEPT
		{
			switch (result)
			{
			case VK_ERROR_INVALID_EXTERNAL_HANDLE:
				return "the handle names no payload this device can open, which is what a handle from another device or a corrupted one reports";
			case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "the device had no memory left to back the imported payload";
			case VK_ERROR_OUT_OF_HOST_MEMORY:	return "the host had no memory left for the imported allocation";
			default:							return "the imported memory was refused";
			}
		}

		struct import_chain final
		{
			vk::ImportMemoryFdInfoKHR fd;
#ifdef VK_USE_PLATFORM_WIN32_KHR
			vk::ImportMemoryWin32HandleInfoKHR win32;
#endif

			int ownedFd = -1;

			void * head = nullptr;
		};

		[[nodiscard]] bool fill_import_chain(vulkan_device * device, const external_handle & handle, import_chain & chain, rhi::error * error) AZO_NOEXCEPT
		{
			const std::optional<vk::ExternalMemoryHandleTypeFlagBits> bit = map_memory_handle_type(handle.type);
			if (!bit)
			{
				return fail(error, error_code::eUnsupportedFeature, "that handle type carries no Vulkan memory");
			}

			switch (transport_of(handle.type))
			{
			case transport::eFd:
			{
				if (!device->externalMemoryFd)
				{
					return fail(error, error_code::eUnsupportedFeature, NoTransport);
				}

				chain.ownedFd = duplicate_for_import(handle.fd);
				if (chain.ownedFd < 0)
				{
					return fail(error, error_code::eInvalidArgument, "import of a handle carrying no file descriptor, or one the process could not duplicate");
				}

				chain.fd.handleType = *bit;
				chain.fd.fd			= chain.ownedFd;
				chain.head			= &chain.fd;
				return succeed(error);
			}

			case transport::eWin32:
			{
#ifdef VK_USE_PLATFORM_WIN32_KHR
				if (!device->externalMemoryWin32)
				{
					return fail(error, error_code::eUnsupportedFeature, NoTransport);
				}

				if (handle.handle == nullptr)
				{
					return fail(error, error_code::eInvalidArgument, "import of a handle carrying no Win32 handle");
				}

				chain.win32.handleType = *bit;
				chain.win32.handle	   = handle.handle;
				chain.head			   = &chain.win32;
				return succeed(error);
#else
				break;
#endif
			}

			case transport::eNone: break;
			}

			return fail(error, error_code::eUnsupportedFeature, NoTransport);
		}

	} // namespace

	bool vulkan_export_buffer(void * impl, const buffer_handle buffer, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.exportBuffer");
		auto * device			 = static_cast<vulkan_device *>(impl);
		const buffer_slot * slot = resolve_buffer(device, buffer);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid buffer handle");
		}

		if (slot->allocation == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "export of a buffer that owns no allocation, which a sparse or placed buffer does not");
		}

		VmaAllocationInfo info{};
		vmaGetAllocationInfo(device->allocator, slot->allocation, &info);

		return export_memory(device, vk::DeviceMemory(info.deviceMemory), slot->exportableHandleTypes, type, out, error);
	}

	bool vulkan_export_texture(void * impl, const texture_handle texture, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.exportTexture");
		auto * device			  = static_cast<vulkan_device *>(impl);
		const texture_slot * slot = device->textureSlots.resolve(texture, HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid texture handle");
		}

		if (slot->allocation == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "export of a texture that owns no allocation, which a sparse or borrowed texture does not");
		}

		VmaAllocationInfo info{};
		vmaGetAllocationInfo(device->allocator, slot->allocation, &info);

		return export_memory(device, vk::DeviceMemory(info.deviceMemory), slot->exportableHandleTypes, type, out, error);
	}

	bool vulkan_export_heap(void * impl, const heap_handle heap, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device		   = static_cast<vulkan_device *>(impl);
		const heap_slot * slot = resolve_heap(device, heap);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid heap handle");
		}

		return export_memory(device, slot->memory, slot->exportableHandleTypes, type, out, error);
	}

	bool vulkan_export_timeline(
		void * impl, const timeline_handle timeline, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device			   = static_cast<vulkan_device *>(impl);
		const timeline_slot * slot = device->timelineSlots.resolve(timeline, HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid timeline handle");
		}

		return export_semaphore(device, slot->semaphore, slot->exportableHandleTypes, type, out, error);
	}

	bool vulkan_export_binary_semaphore(
		void * impl, const binary_semaphore_handle semaphore, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.exportBinarySemaphore");
		auto * device					   = static_cast<vulkan_device *>(impl);
		const binary_semaphore_slot * slot = device->binarySemaphoreSlots.resolve(
			binary_semaphore_handle{
				.index		= semaphore.index & ~DeviceBinarySemaphoreBit,
				.generation = semaphore.generation,
			},
			HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid binary semaphore handle");
		}

		return export_semaphore(device, slot->semaphore, slot->exportableHandleTypes, type, out, error);
	}

	buffer_handle vulkan_import_buffer(void * impl, const external_buffer_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.importBuffer");
		auto * device = static_cast<vulkan_device *>(impl);

		if (desc.desc.size == 0)
		{
			return fail_value<buffer_handle>(error, error_code::eInvalidArgument, "imported buffer size must be greater than zero");
		}

		if (desc.desc.allowSparseBinding)
		{
			return fail_value<buffer_handle>(
				error, error_code::eInvalidArgument, "a sparse buffer binds its own pages and cannot be built over imported memory");
		}

		if (!vulkan_refuse_ray_tracing_usage(desc.desc.usage, device->caps.supportsRayTracing, error))
		{
			return buffer_handle{};
		}

		const std::optional<vk::ExternalMemoryHandleTypeFlagBits> bit = map_memory_handle_type(desc.handle.type);
		if (!bit)
		{
			return fail_value<buffer_handle>(error, error_code::eUnsupportedFeature, "that handle type carries no Vulkan memory");
		}

		const vk::ExternalMemoryBufferCreateInfo externalInfo(*bit);
		vk::BufferCreateInfo bufferCreateInfo({}, desc.desc.size, map_buffer_usage(desc.desc.usage), vk::SharingMode::eExclusive);
		bufferCreateInfo.pNext = &externalInfo;

		import_chain chain{};
		if (!fill_import_chain(device, desc.handle, chain, error))
		{
			return buffer_handle{};
		}

		auto fdGuard = make_scope_exit(
			[&] AZO_NOEXCEPT
			{
				release_unconsumed(chain.ownedFd);
			});

		const VkBufferCreateInfo bufferInfo = bufferCreateInfo;
		VmaAllocationCreateFlags allocFlags = 0;
		VmaAllocationCreateInfo allocInfo{};
		allocInfo.usage = map_buffer_memory_usage(desc.desc.memory, allocFlags);
		allocInfo.flags = allocFlags;

		VkBuffer raw			 = VK_NULL_HANDLE;
		VmaAllocation allocation = nullptr;
		if (const VkResult result = vmaCreateDedicatedBuffer(device->allocator, &bufferInfo, &allocInfo, chain.head, &raw, &allocation, nullptr);
			result != VK_SUCCESS)
		{
			return fail_native_value<buffer_handle>(error, import_failure(result), static_cast<vk::Result>(result));
		}

		profile_vma_allocation(device->allocator, allocation, GpuBufferPool);

		fdGuard.release();

		name_vulkan_object(device, vk::ObjectType::eBuffer, std::bit_cast<std::uint64_t>(raw), desc.desc.debugName);

		VkMemoryPropertyFlags memFlags = 0;
		vmaGetAllocationMemoryProperties(device->allocator, allocation, &memFlags);
		const bool mappable = (allocFlags & (VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT)) != 0;

		VmaAllocationInfo allocated{};
		vmaGetAllocationInfo(device->allocator, allocation, &allocated);
		if (mappable && allocated.pMappedData == nullptr)
		{
			profile_vma_release(allocation, GpuBufferPool);
			vmaDestroyBuffer(device->allocator, raw, allocation);
			return fail_value<buffer_handle>(
				error, error_code::eNativeApiError, "a host visible imported buffer came back from VMA without the mapping it asked for");
		}

		const buffer_handle handle = device->bufferSlots.store(buffer_slot{
			.buffer		 = raw,
			.allocation	 = allocation,
			.size		 = desc.desc.size,
			.coherent	 = (memFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0,
			.hostVisible = mappable,
			.mapped		 = allocated.pMappedData,
			.desc		 = detail_rhi::recorded(desc.desc),
		});

		if (!handle.is_valid())
		{
			profile_vma_release(allocation, GpuBufferPool);
			vmaDestroyBuffer(device->allocator, raw, allocation);
			return fail_value<buffer_handle>(error, error_code::eOutOfHostMemory, "Vulkan imported buffer handle tracking failed");
		}

		return return_value(handle, error);
	}

	texture_handle vulkan_import_texture(void * impl, const external_texture_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.importTexture");
		auto * device = static_cast<vulkan_device *>(impl);

		if (desc.desc.allowSparseBinding)
		{
			return fail_value<texture_handle>(
				error, error_code::eInvalidArgument, "a sparse texture binds its own tiles and cannot be built over imported memory");
		}

		vk::ImageCreateInfo imageCreateInfo{};
		if (!vulkan_image_create_info(desc.desc, imageCreateInfo, error))
		{
			return texture_handle{};
		}

		const std::optional<vk::ExternalMemoryHandleTypeFlagBits> bit = map_memory_handle_type(desc.handle.type);
		if (!bit)
		{
			return fail_value<texture_handle>(error, error_code::eUnsupportedFeature, "that handle type carries no Vulkan memory");
		}

		const vk::ExternalMemoryImageCreateInfo externalInfo(*bit);
		imageCreateInfo.pNext = &externalInfo;

		import_chain chain{};
		if (!fill_import_chain(device, desc.handle, chain, error))
		{
			return texture_handle{};
		}

		auto fdGuard = make_scope_exit(
			[&] AZO_NOEXCEPT
			{
				release_unconsumed(chain.ownedFd);
			});

		const VkImageCreateInfo imageInfo	= imageCreateInfo;
		VmaAllocationCreateFlags allocFlags = 0;
		VmaAllocationCreateInfo allocInfo{};
		allocInfo.usage = map_memory_usage(desc.desc.memory, allocFlags);
		allocInfo.flags = allocFlags;

		VkImage image			 = VK_NULL_HANDLE;
		VmaAllocation allocation = nullptr;
		if (const VkResult result = vmaCreateDedicatedImage(device->allocator, &imageInfo, &allocInfo, chain.head, &image, &allocation, nullptr);
			result != VK_SUCCESS)
		{
			return fail_native_value<texture_handle>(error, import_failure(result), static_cast<vk::Result>(result));
		}

		profile_vma_allocation(device->allocator, allocation, GpuTexturePool);

		fdGuard.release();

		texture_desc imported		   = desc.desc;
		imported.exportableHandleTypes = {};

		return vulkan_finish_texture(device, imported, image, allocation, error);
	}

	heap_handle vulkan_import_heap(void * impl, const external_heap_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.importHeap");
		auto * device = static_cast<vulkan_device *>(impl);

		if (desc.desc.size == 0)
		{
			return fail_value<heap_handle>(error, error_code::eInvalidArgument, "imported heap size must be greater than zero");
		}

		std::uint32_t typeIndex = 0;
		bool hostVisible		= false;
		bool coherent			= false;
		if (!find_memory_type_for_heap(device->phys, device->dispatch, desc.desc.type, typeIndex, hostVisible, coherent))
		{
			return fail_value<heap_handle>(error, error_code::eUnsupportedFeature, "no memory type matches the imported heap");
		}

		import_chain chain{};
		if (!fill_import_chain(device, desc.handle, chain, error))
		{
			return heap_handle{};
		}

		auto fdGuard = make_scope_exit(
			[&] AZO_NOEXCEPT
			{
				release_unconsumed(chain.ownedFd);
			});

		vk::MemoryAllocateInfo allocateInfo(desc.desc.size, typeIndex);
		allocateInfo.pNext = chain.head;

		const auto allocated = device->device.allocateMemory(allocateInfo, nullptr, device->dispatch);
		if (allocated.result != vk::Result::eSuccess)
		{
			return fail_native_value<heap_handle>(error, import_failure(static_cast<VkResult>(allocated.result)), allocated.result);
		}

		profile_device_memory(allocated.value, desc.desc.size);

		fdGuard.release();

		void * mapped = nullptr;
		if (hostVisible)
		{
			if (const vk::Result mapResult = device->device.mapMemory(allocated.value, 0, VK_WHOLE_SIZE, vk::MemoryMapFlags{}, &mapped, device->dispatch);
				mapResult != vk::Result::eSuccess)
			{
				profile_device_memory_release(allocated.value);
				device->device.freeMemory(allocated.value, nullptr, device->dispatch);
				return fail_native_value<heap_handle>(error, "vkMapMemory failed for a host visible imported heap", mapResult);
			}
		}

		const heap_handle handle = device->heapSlots.store(heap_slot{
			.memory			 = allocated.value,
			.size			 = desc.desc.size,
			.memoryTypeIndex = typeIndex,
			.hostVisible	 = hostVisible,
			.coherent		 = coherent,
			.mapped			 = mapped,
		});

		if (!handle.is_valid())
		{
			profile_device_memory_release(allocated.value);
			device->device.freeMemory(allocated.value, nullptr, device->dispatch);
			return fail_value<heap_handle>(error, error_code::eOutOfHostMemory, "Vulkan imported heap handle tracking failed");
		}

		return return_value(handle, error);
	}

	namespace
	{
		[[nodiscard]] bool import_semaphore_payload(
			vulkan_device * device, const vk::Semaphore semaphore, const external_handle & handle, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.importSemaphorePayload");
			const std::optional<vk::ExternalSemaphoreHandleTypeFlagBits> bit = map_semaphore_handle_type(handle.type);
			if (!bit)
			{
				return fail(error, error_code::eUnsupportedFeature, "that handle type carries no Vulkan semaphore");
			}

			switch (transport_of(handle.type))
			{
			case transport::eFd:
			{
				if (!device->externalSemaphoreFd)
				{
					return fail(error, error_code::eUnsupportedFeature, NoTransport);
				}

				const int owned = duplicate_for_import(handle.fd);
				if (owned < 0)
				{
					return fail(error, error_code::eInvalidArgument, "import of a handle carrying no file descriptor, or one the process could not duplicate");
				}

				vk::ImportSemaphoreFdInfoKHR info;
				info.semaphore	= semaphore;
				info.handleType = *bit;
				info.fd			= owned;
				if (const vk::Result imported = device->device.importSemaphoreFdKHR(info, device->dispatch); imported != vk::Result::eSuccess)
				{
					release_unconsumed(owned);
					return fail_native(error, "the imported semaphore payload was refused, which is how a handle from another device fails", imported);
				}

				return succeed(error);
			}

			case transport::eWin32:
			{
#ifdef VK_USE_PLATFORM_WIN32_KHR
				if (!device->externalSemaphoreWin32)
				{
					return fail(error, error_code::eUnsupportedFeature, NoTransport);
				}

				if (handle.handle == nullptr)
				{
					return fail(error, error_code::eInvalidArgument, "import of a handle carrying no Win32 handle");
				}

				vk::ImportSemaphoreWin32HandleInfoKHR info;
				info.semaphore	= semaphore;
				info.handleType = *bit;
				info.handle		= handle.handle;
				if (const vk::Result imported = device->device.importSemaphoreWin32HandleKHR(info, device->dispatch); imported != vk::Result::eSuccess)
				{
					return fail_native(error, "the imported semaphore payload was refused, which is how a handle from another device fails", imported);
				}

				return succeed(error);
#else
				break;
#endif
			}

			case transport::eNone: break;
			}

			return fail(error, error_code::eUnsupportedFeature, NoTransport);
		}
	} // namespace

	timeline_handle vulkan_import_timeline(void * impl, const external_timeline_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.importTimeline");
		auto * device = static_cast<vulkan_device *>(impl);

		const vk::SemaphoreTypeCreateInfo typeInfo(vk::SemaphoreType::eTimeline, 0);
		const auto created = device->device.createSemaphore(vk::SemaphoreCreateInfo({}, &typeInfo), nullptr, device->dispatch);
		if (created.result != vk::Result::eSuccess)
		{
			return fail_native_value<timeline_handle>(error, "Vulkan imported timeline creation failed", created.result);
		}

		const vk::Semaphore semaphore = created.value;
		auto semaphoreGuard			  = make_scope_exit(
			[&] AZO_NOEXCEPT
			{
				device->device.destroySemaphore(semaphore, nullptr, device->dispatch);
			});

		if (!import_semaphore_payload(device, semaphore, desc.handle, error))
		{
			return timeline_handle{};
		}

		name_vulkan_object(device, vk::ObjectType::eSemaphore, std::bit_cast<std::uint64_t>(static_cast<VkSemaphore>(semaphore)), desc.desc.debugName);

		const timeline_handle handle = device->timelineSlots.store(timeline_slot{ .semaphore = semaphore });
		if (!handle.is_valid())
		{
			return fail_value<timeline_handle>(error, error_code::eOutOfHostMemory, "Vulkan imported timeline handle tracking failed");
		}

		semaphoreGuard.release();

		return return_value(handle, error);
	}

	binary_semaphore_handle vulkan_import_binary_semaphore(void * impl, const external_binary_semaphore_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.importBinarySemaphore");
		auto * device	   = static_cast<vulkan_device *>(impl);
		const auto created = device->device.createSemaphore(vk::SemaphoreCreateInfo{}, nullptr, device->dispatch);
		if (created.result != vk::Result::eSuccess)
		{
			return fail_native_value<binary_semaphore_handle>(error, "Vulkan imported binary semaphore creation failed", created.result);
		}

		const vk::Semaphore semaphore = created.value;
		auto semaphoreGuard			  = make_scope_exit(
			[&] AZO_NOEXCEPT
			{
				device->device.destroySemaphore(semaphore, nullptr, device->dispatch);
			});

		if (!import_semaphore_payload(device, semaphore, desc.handle, error))
		{
			return binary_semaphore_handle{};
		}

		name_vulkan_object(device, vk::ObjectType::eSemaphore, std::bit_cast<std::uint64_t>(static_cast<VkSemaphore>(semaphore)), desc.desc.debugName);

		binary_semaphore_handle handle = device->binarySemaphoreSlots.store(binary_semaphore_slot{ .semaphore = semaphore });
		if (!handle.is_valid())
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eOutOfHostMemory, "Vulkan imported binary semaphore handle tracking failed");
		}

		semaphoreGuard.release();
		handle.index |= DeviceBinarySemaphoreBit;

		return return_value(handle, error);
	}

	bool vulkan_close_exported_handle([[maybe_unused]] void * impl, const external_handle & handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.closeExportedHandle");
		switch (handle.type)
		{
		case external_handle_type::eOpaqueFd:
		case external_handle_type::eDmaBuf:	  release_unconsumed(handle.fd); return succeed(error);

		// NOLINTNEXTLINE(bugprone-branch-clone): off Windows the CloseHandle below compiles away and this matches the Kmt case.
		case external_handle_type::eOpaqueWin32:
		case external_handle_type::eD3D12Resource:
		case external_handle_type::eD3D12Heap:
		case external_handle_type::eD3D12Fence:
#ifdef VK_USE_PLATFORM_WIN32_KHR
			if (handle.handle != nullptr)
			{
				AZO_DISCARD(CloseHandle(handle.handle));
			}
#endif
			return succeed(error);

		case external_handle_type::eOpaqueWin32Kmt: return succeed(error);

		case external_handle_type::eMtlSharedEvent:
		case external_handle_type::eMtlSharedTexture: break;
		}

		return fail(error, error_code::eInvalidArgument, "this backend does not produce handles of that type, so it has nothing to release");
	}

	const external_sharing_api & external_sharing_block() AZO_NOEXCEPT
	{
		static const external_sharing_api block
		{
			.exportBuffer		   = &vulkan_export_buffer,
			.exportHeap			   = &vulkan_export_heap,
			.exportTexture		   = &vulkan_export_texture,
			.exportTimeline		   = &vulkan_export_timeline,
			.exportBinarySemaphore = &vulkan_export_binary_semaphore,
			.importBuffer		   = &vulkan_import_buffer,
			.importHeap			   = &vulkan_import_heap,
			.importTexture		   = &vulkan_import_texture,
			.importTimeline		   = &vulkan_import_timeline,
			.importBinarySemaphore = &vulkan_import_binary_semaphore,
			.closeExportedHandle   = &vulkan_close_exported_handle,
		};

		return block;
	}

} // namespace azo::rhi::vulkan
