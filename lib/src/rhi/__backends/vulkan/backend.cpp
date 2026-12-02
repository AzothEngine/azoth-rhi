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
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/scope_exit.hpp"
#include "azoth/rhi/backend/__detail/table_validation.hpp"
#include "azoth/rhi/backend/device_tag.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/__detail/blend_state.hpp"
#include "azoth/rhi/backend/support/__detail/resource_record.hpp"
#include "azoth/rhi/backend/support/__detail/subresource.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/debug_break.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/native/device_config.hpp"
#include "azoth/rhi/native/surface_payloads.hpp"
#include "azoth/rhi/native/vulkan_config.hpp"
#include "azoth/rhi/native/vulkan_native.hpp"
#include "azoth/rhi/resources/binding_abi.hpp"

#include "__backends/registration.hpp"
#include "__backends/vulkan/internal.hpp"
#include "__backends/vulkan/swapchain_bundle.hpp"
#include "__detail/driver_version.hpp"

#include <vk_mem_alloc.h>
#include <vulkan/vk_platform.h>
#include <vulkan/vulkan_core.h>

#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_hpp_macros.hpp>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace azo::rhi
{
	namespace vulkan
	{
		[[nodiscard]] buffer_slot * resolve_buffer(vulkan_device * device, buffer_handle handle) AZO_NOEXCEPT
		{
			return device->bufferSlots.resolve(handle, HandleAlreadyChecked);
		}

		[[nodiscard]] bool bound_buffer_range(VkDeviceSize bufferSize, std::uint64_t offset, std::uint64_t & size) AZO_NOEXCEPT
		{
			if (offset > bufferSize)
			{
				return false;
			}

			const std::uint64_t remaining = bufferSize - offset;

			if (size == std::numeric_limits<std::uint64_t>::max())
			{
				size = remaining;
			}
			else if (size > remaining)
			{
				return false;
			}

			return true;
		}

		[[nodiscard]] vk::PipelineLayout resolve_pipeline_layout(vulkan_device * device, pipeline_layout_handle handle) AZO_NOEXCEPT
		{
			const pipeline_layout_slot * slot = device->pipelineLayoutSlots.resolve(handle, HandleAlreadyChecked);

			return slot != nullptr ? slot->layout : vk::PipelineLayout{};
		}

		[[nodiscard]] vk::Image resolve_texture(const vulkan_device * device, texture_handle handle) AZO_NOEXCEPT
		{
			const texture_slot * slot = device->textureSlots.resolve(handle, HandleAlreadyChecked);

			return slot != nullptr ? vk::Image{ slot->image } : vk::Image{};
		}

		[[nodiscard]] const texture_view_slot * resolve_texture_view_slot(const vulkan_device * device, texture_view_handle handle) AZO_NOEXCEPT
		{
			return device->textureViewSlots.resolve(handle, HandleAlreadyChecked);
		}

		[[nodiscard]] vk::ImageView resolve_texture_view(const vulkan_device * device, texture_view_handle handle) AZO_NOEXCEPT
		{
			const texture_view_slot * slot = resolve_texture_view_slot(device, handle);

			return slot != nullptr ? slot->view : vk::ImageView{};
		}

		[[nodiscard]] vk::Pipeline resolve_graphics_pipeline(vulkan_device * device, graphics_pipeline_handle handle) AZO_NOEXCEPT
		{
			const graphics_pipeline_slot * slot = device->graphicsPipelineSlots.resolve(handle, HandleAlreadyChecked);

			return slot != nullptr ? slot->pipeline : vk::Pipeline{};
		}

		[[nodiscard]] vk::Semaphore resolve_timeline(vulkan_device * device, timeline_handle handle) AZO_NOEXCEPT
		{
			const timeline_slot * slot = device->timelineSlots.resolve(handle, HandleAlreadyChecked);

			return slot != nullptr ? slot->semaphore : vk::Semaphore{};
		}

		[[nodiscard]] vk::Semaphore resolve_binary_semaphore(vulkan_device * device, binary_semaphore_handle handle) AZO_NOEXCEPT
		{
			if ((handle.index & DeviceBinarySemaphoreBit) != 0)
			{
				const std::uint32_t index				 = handle.index & ~DeviceBinarySemaphoreBit;
				const binary_semaphore_slot * const slot = device->binarySemaphoreSlots.resolve(
					binary_semaphore_handle{
						.index		= index,
						.generation = handle.generation,
					},
					true);
				return slot != nullptr ? slot->semaphore : vk::Semaphore{};
			}

			const std::uint32_t swapchainId = (handle.index >> SwapchainIdShift) & SwapchainIdMask;
			const std::uint32_t slot		= handle.index & SwapchainSlotMask;
			for (const std::unique_ptr<vulkan_swapchain> & sc : device->swapchains)
			{
				if (sc->id == swapchainId && slot < sc->semaphores.size())
				{
					return sc->semaphores
						[slot]; // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): The slot is checked against the size above.
				}
			}

			return {};
		}

		[[nodiscard]] vulkan_backend_owner & backend_owner()
		{
			static vulkan_backend_owner s_Owner;

			return s_Owner;
		}

		[[nodiscard]] bool ensure_dispatcher_initialized(vulkan_backend_owner & owner)
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.initDispatcher");
			if (owner.dispatch.vkGetInstanceProcAddr != nullptr)
			{
				return true;
			}

			auto getInstanceProcAddr = VULKAN_HPP_DEFAULT_DISPATCHER.vkGetInstanceProcAddr;
			if (getInstanceProcAddr == nullptr)
			{
				if (!owner.loader.has_value())
				{
					owner.loader.emplace(native::staged_vulkan_loader().string());
				}

				if (!owner.loader->success())
				{
					return false;
				}

				getInstanceProcAddr = owner.loader->getProcAddress<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr");
				if (getInstanceProcAddr == nullptr)
				{
					return false;
				}
			}

			owner.dispatch.init(getInstanceProcAddr);

			VULKAN_HPP_DEFAULT_DISPATCHER.init(getInstanceProcAddr);

			return true;
		}

		std::pair<std::uint32_t, std::uint32_t> resolve_api_version(api_version requested) AZO_NOEXCEPT
		{
			if (requested.major == 0 && requested.minor == 0)
			{
				return { 1, 3 };
			}

			return { requested.major, requested.minor };
		}

		std::uint32_t pack_vk_api_version(std::uint32_t major, std::uint32_t minor) AZO_NOEXCEPT
		{
			return VK_MAKE_API_VERSION(0, major, minor, 0);
		}

		namespace
		{
			[[nodiscard]] bool resolve_native_policy(const native_validation_policy policy, const validation_mode mode) AZO_NOEXCEPT
			{
				switch (policy)
				{
				case native_validation_policy::eEnabled:			  return true;
				case native_validation_policy::eDisabled:			  return false;
				case native_validation_policy::eFollowValidationMode: return mode == validation_mode::eDeveloper || mode == validation_mode::eCapture;
				}

				return false;
			}

		} // namespace

		void report_instance_message(
			const vulkan_instance * instance, const validation_message_severity severity, const char * source, const char * message) AZO_NOEXCEPT
		{
			if (message == nullptr)
			{
				return;
			}

			if (instance != nullptr && instance->onMessage != nullptr)
			{
				instance->onMessage(severity, message, instance->messageUserData);
				return;
			}

			std::cerr << '[' << source << "] " << message << '\n';
		}

		VKAPI_ATTR VkBool32 VKAPI_CALL debug_messenger_callback(vk::DebugUtilsMessageSeverityFlagBitsEXT severity,
			[[maybe_unused]] vk::DebugUtilsMessageTypeFlagsEXT types, const vk::DebugUtilsMessengerCallbackDataEXT * data, void * userData) AZO_NOEXCEPT
		{
			auto * instance		 = static_cast<vulkan_instance *>(userData);
			const bool isError	 = severity >= vk::DebugUtilsMessageSeverityFlagBitsEXT::eError;
			const bool isWarning = !isError && severity >= vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning;
			if (isError)
			{
				instance->validationErrors.fetch_add(1, std::memory_order_relaxed);
			}
			else if (isWarning)
			{
				instance->validationWarnings.fetch_add(1, std::memory_order_relaxed);
			}

			if (data != nullptr)
			{
				report_instance_message(
					instance, isError ? validation_message_severity::eError : validation_message_severity::eWarning, "vulkan validation", data->pMessage);
			}

			if ((isError && instance->breakOnError) || (isWarning && instance->breakOnWarning))
			{
				AZO_RHI_DEBUG_BREAK();
			}

			return VK_FALSE;
		}

		[[nodiscard]] std::unique_ptr<vulkan_instance> build_instance(const instance_desc & desc, rhi::error * error)
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.buildInstance");
			const auto config = native::find_instance_config<vulkan_api>(desc.backendConfigs);
			if (config.malformed)
			{
				*error = rhi::error{
					.code	 = error_code::eInvalidArgument,
					.message = "the Vulkan instance configuration block declares an unsupported size or version",
				};

				return nullptr;
			}

			vulkan_backend_owner & owner = backend_owner();
			if (!ensure_dispatcher_initialized(owner))
			{
				*error = rhi::error{
					.code	 = error_code::eNativeApiError,
					.message = "no Vulkan loader could be opened",
				};

				return nullptr;
			}

			const auto instanceFail = [error](const char * message, vk::Result result) -> std::unique_ptr<vulkan_instance>
			{
				fail_native(error, message, result);
				return nullptr;
			};

			const auto enumeratedExts = enumerate<vk::ExtensionProperties>(
				[&](std::uint32_t * count, vk::ExtensionProperties * values)
				{
					return vk::enumerateInstanceExtensionProperties(nullptr, count, values, owner.dispatch);
				});
			if (enumeratedExts.result != vk::Result::eSuccess)
			{
				return instanceFail("Vulkan instance extension enumeration failed", enumeratedExts.result);
			}

			const azo::vector<vk::ExtensionProperties> & availExts = enumeratedExts.value;
			auto extAvailable									   = [&](const char * name)
			{
				return std::ranges::any_of(availExts,
					[name](const vk::ExtensionProperties & ep)
					{
						return std::strcmp(ep.extensionName, name) == 0;
					});
			};

			azo::vector<const char *> instanceExts;
			vk::InstanceCreateFlags instanceFlags{};
			if (extAvailable(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME))
			{
				instanceExts.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
				instanceFlags |= vk::InstanceCreateFlagBits::eEnumeratePortabilityKHR;
			}

			if (extAvailable(VK_EXT_DEBUG_UTILS_EXTENSION_NAME))
			{
				instanceExts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
			}

			for (const char * surfaceExt : {
					 VK_KHR_SURFACE_EXTENSION_NAME,
					 "VK_EXT_metal_surface",
					 "VK_MVK_macos_surface",
					 "VK_KHR_win32_surface",
					 "VK_KHR_xlib_surface",
					 "VK_KHR_xcb_surface",
					 "VK_KHR_wayland_surface",
				 })
			{
				if (extAvailable(surfaceExt))
				{
					instanceExts.push_back(surfaceExt);
				}
			}

			const native_validation_desc & native = desc.nativeValidation;
			const auto enumeratedLayers			  = enumerate<vk::LayerProperties>(
				[&](std::uint32_t * count, vk::LayerProperties * values)
				{
					return vk::enumerateInstanceLayerProperties(count, values, owner.dispatch);
				});
			if (enumeratedLayers.result != vk::Result::eSuccess)
			{
				return instanceFail("Vulkan instance layer enumeration failed", enumeratedLayers.result);
			}

			const azo::vector<vk::LayerProperties> & availLayers = enumeratedLayers.value;
			auto layerAvailable									 = [&](const char * name)
			{
				return std::ranges::any_of(availLayers,
					[name](const vk::LayerProperties & lp)
					{
						return std::strcmp(lp.layerName, name) == 0;
					});
			};

			azo::vector<const char *> layers;
			const bool wantApiValidation = resolve_native_policy(native.apiValidation, desc.validation);
			if (wantApiValidation && layerAvailable("VK_LAYER_KHRONOS_validation"))
			{
				layers.push_back("VK_LAYER_KHRONOS_validation");
			}

			for (const char * extra : native.extraNativeLayers)
			{
				if (extra != nullptr && layerAvailable(extra))
				{
					layers.push_back(extra);
				}
			}

			for (const char * extra : native.extraNativeExtensions)
			{
				if (extra != nullptr && extAvailable(extra))
				{
					instanceExts.push_back(extra);
				}
			}

			if (config.block != nullptr)
			{
				for (const char * extra : config.block->instanceExtensions)
				{
					if (extra == nullptr)
					{
						continue;
					}

					if (!extAvailable(extra))
					{
						*error = rhi::error{
							.code	 = error_code::eUnsupportedFeature,
							.message = "an instance extension named in the Vulkan configuration block is not supported by the loader",
						};

						return nullptr;
					}

					const bool alreadyEnabled = std::ranges::any_of(instanceExts,
						[extra](const char * name) AZO_NOEXCEPT
						{
							return std::strcmp(name, extra) == 0;
						});
					if (!alreadyEnabled)
					{
						instanceExts.push_back(extra);
					}
				}
			}

			azo::vector<vk::ValidationFeatureEnableEXT> validationEnables;
			if (wantApiValidation)
			{
				if (resolve_native_policy(native.synchronizationValidation, desc.validation))
				{
					validationEnables.push_back(vk::ValidationFeatureEnableEXT::eSynchronizationValidation);
				}

				if (resolve_native_policy(native.gpuBasedValidation, desc.validation))
				{
					validationEnables.push_back(vk::ValidationFeatureEnableEXT::eGpuAssisted);
				}

				if (resolve_native_policy(native.bestPractices, desc.validation))
				{
					validationEnables.push_back(vk::ValidationFeatureEnableEXT::eBestPractices);
				}
			}

			vk::ValidationFeaturesEXT validationFeatures{};
			const bool useValidationFeatures = !validationEnables.empty() && extAvailable(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
			if (useValidationFeatures)
			{
				instanceExts.push_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
				validationFeatures.setEnabledValidationFeatures(validationEnables);
			}

			const auto [apiMajor, apiMinor]	 = resolve_api_version(config.block != nullptr ? config.block->minimumInstanceVersion : api_version{});
			const std::uint32_t requestedApi = pack_vk_api_version(apiMajor, apiMinor);
			const auto loaderApi			 = vk::enumerateInstanceVersion(owner.dispatch);
			if (loaderApi.result != vk::Result::eSuccess)
			{
				return instanceFail("Vulkan loader version query failed", loaderApi.result);
			}

			if (requestedApi > loaderApi.value)
			{
				*error = rhi::error{
					.code	 = error_code::eUnsupportedFeature,
					.message = "requested Vulkan version exceeds the loader instance version",
				};

				return nullptr;
			}

			const vk::ApplicationInfo appInfo(desc.applicationName,
				VK_MAKE_VERSION(desc.applicationVersionMajor, desc.applicationVersionMinor, 0),
				desc.engineName,
				VK_MAKE_VERSION(desc.engineVersionMajor, desc.engineVersionMinor, 0),
				requestedApi);
			vk::InstanceCreateInfo instInfo(instanceFlags, &appInfo);
			instInfo.setPEnabledExtensionNames(instanceExts);
			instInfo.setPEnabledLayerNames(layers);
			if (useValidationFeatures)
			{
				instInfo.pNext = &validationFeatures;
			}

			std::unique_ptr<vulkan_instance> instance{ new (std::nothrow) vulkan_instance() };
			if (instance == nullptr)
			{
				*error = rhi::error{
					.code	 = error_code::eOutOfHostMemory,
					.message = "Vulkan instance allocation failed",
				};

				return nullptr;
			}

			instance->object = publishing_object<published<instance_api, &instance_block>, published<external_capability_api, &external_capability_block>>();
			instance->breakOnError	  = native.breakOnError;
			instance->breakOnWarning  = native.breakOnWarning;
			instance->onMessage		  = native.onMessage;
			instance->messageUserData = native.messageUserData;
			instance->dispatch		  = owner.dispatch;

			const auto created = vk::createInstance(instInfo, nullptr, instance->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return instanceFail("Vulkan instance creation failed", created.result);
			}

			instance->instance	 = created.value;
			instance->apiVersion = api_version{
				.major = apiMajor,
				.minor = apiMinor,
			};
			instance->debugUtils = extAvailable(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

			instance->dispatch.init(instance->instance);

			VULKAN_HPP_DEFAULT_DISPATCHER.init(instance->instance);

			if (instance->debugUtils && wantApiValidation)
			{
				vk::DebugUtilsMessengerCreateInfoEXT messengerInfo;
				messengerInfo.messageSeverity = vk::DebugUtilsMessageSeverityFlagBitsEXT::eError | vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning;
				messengerInfo.messageType	  = vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral | vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation |
												vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance;
				messengerInfo.pfnUserCallback = &debug_messenger_callback;
				messengerInfo.pUserData		  = instance.get();

				const auto messenger = instance->instance.createDebugUtilsMessengerEXT(messengerInfo, nullptr, instance->dispatch);
				if (messenger.result == vk::Result::eSuccess)
				{
					instance->debugMessenger = messenger.value;
				}
			}

			return instance;
		}

		[[nodiscard]] vulkan_instance * make_owned_instance(const instance_desc & desc, rhi::error * error)
		{
			std::unique_ptr<vulkan_instance> instance = build_instance(desc, error);
			if (!instance)
			{
				return nullptr;
			}

			vulkan_backend_owner & owner = backend_owner();
			vulkan_instance * raw		 = instance.get();
			owner.instances.push_back(std::move(instance));

			return raw;
		}

		namespace
		{
			[[nodiscard]] bool vulkan_calibration_domains(
				vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch, vk::TimeDomainEXT & hostDomain) AZO_NOEXCEPT
			{
				const auto enumerated = enumerate<vk::TimeDomainEXT>(
					[&](std::uint32_t * count, vk::TimeDomainEXT * values)
					{
						return phys.getCalibrateableTimeDomainsEXT(count, values, dispatch);
					});
				if (enumerated.result != vk::Result::eSuccess)
				{
					return false;
				}

				const azo::vector<vk::TimeDomainEXT> & domains = enumerated.value;
				const auto hasDomain						   = [&domains](vk::TimeDomainEXT domain) AZO_NOEXCEPT
				{
					return std::ranges::find(domains, domain) != domains.end();
				};

#ifdef _WIN32
				hostDomain = vk::TimeDomainEXT::eQueryPerformanceCounter;
#else
				hostDomain = hasDomain(vk::TimeDomainEXT::eClockMonotonicRaw) ? vk::TimeDomainEXT::eClockMonotonicRaw : vk::TimeDomainEXT::eClockMonotonic;
#endif
				return hasDomain(vk::TimeDomainEXT::eDevice) && hasDomain(hostDomain);
			}

			[[nodiscard]] azo::vector<vk::QueueFamilyProperties> query_queue_families(
				vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch)
			{
				std::uint32_t count = 0;
				phys.getQueueFamilyProperties(&count, nullptr, dispatch);
				azo::vector<vk::QueueFamilyProperties> families(count);
				if (count != 0)
				{
					phys.getQueueFamilyProperties(&count, families.data(), dispatch);
					families.resize(count);
				}

				return families;
			}

			[[nodiscard]] constexpr bool can_back_graphics_queue(const vk::QueueFlags flags) AZO_NOEXCEPT
			{
				return static_cast<bool>(flags & vk::QueueFlagBits::eGraphics) && static_cast<bool>(flags & vk::QueueFlagBits::eCompute);
			}
		} // namespace

		static_assert(can_back_graphics_queue(vk::QueueFlagBits::eGraphics | vk::QueueFlagBits::eCompute));
		static_assert(!can_back_graphics_queue(vk::QueueFlagBits::eGraphics | vk::QueueFlagBits::eTransfer), "a graphics family without compute was accepted");
		static_assert(!can_back_graphics_queue(vk::QueueFlagBits::eCompute | vk::QueueFlagBits::eTransfer), "a family without graphics was accepted");

		[[nodiscard]] const char * vulkan_adapter_refusal(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.adapterRefusal");
			const std::uint32_t adapterApi = phys.getProperties(dispatch).apiVersion;
			if (adapterApi < pack_vk_api_version(1, 2))
			{
				return "this adapter reports a Vulkan version below 1.2, which the backend requires";
			}

			const azo::vector<vk::QueueFamilyProperties> qfs = query_queue_families(phys, dispatch);
			bool anyGraphicsFamily							 = false;
			bool foundGraphics								 = false;
			for (const vk::QueueFamilyProperties & qf : qfs)
			{
				if (!static_cast<bool>(qf.queueFlags & vk::QueueFlagBits::eGraphics))
				{
					continue;
				}

				anyGraphicsFamily = true;

				if (can_back_graphics_queue(qf.queueFlags))
				{
					foundGraphics = true;
					break;
				}
			}

			if (!foundGraphics)
			{
				return anyGraphicsFamily ? "every Vulkan graphics queue family on this adapter lacks compute, which the RHI's graphics queue promises"
										 : "no Vulkan graphics queue family";
			}

			const auto enumeratedExts = enumerate<vk::ExtensionProperties>(
				[&](std::uint32_t * count, vk::ExtensionProperties * values)
				{
					return phys.enumerateDeviceExtensionProperties(nullptr, count, values, dispatch);
				});
			if (enumeratedExts.result != vk::Result::eSuccess)
			{
				return "Vulkan device extension enumeration failed on this adapter";
			}

			const azo::vector<vk::ExtensionProperties> & availableExts = enumeratedExts.value;
			const auto hasExt										   = [&availableExts](const char * name) AZO_NOEXCEPT
			{
				return std::ranges::any_of(availableExts,
					[name](const vk::ExtensionProperties & ep)
					{
						return std::strcmp(ep.extensionName, name) == 0;
					});
			};

			if (!hasExt(VK_KHR_SWAPCHAIN_EXTENSION_NAME))
			{
				return "this adapter does not support VK_KHR_swapchain, which the backend enables on every device";
			}

			if (adapterApi < pack_vk_api_version(1, 3) && !hasExt(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME))
			{
				return "Vulkan below 1.3 requires VK_KHR_synchronization2";
			}

			return nullptr;
		}

		[[nodiscard]] vulkan_device * make_owned_device(vulkan_instance * instance, const device_desc & desc, rhi::error * error)
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createDevice");
			vulkan_backend_owner & owner = backend_owner();

			const auto deviceFail = [error](const char * message, vk::Result result) -> vulkan_device *
			{
				fail_native(error, message, result);
				return nullptr;
			};

			const auto config = native::find_device_config<vulkan_api>(desc.backendConfigs);
			if (config.malformed)
			{
				*error = rhi::error{
					.code	 = error_code::eInvalidArgument,
					.message = "the Vulkan configuration block declares a size or version this backend cannot read",
				};

				return nullptr;
			}

			const auto enumerated = enumerate<vk::PhysicalDevice>(
				[&](std::uint32_t * count, vk::PhysicalDevice * values)
				{
					return instance->instance.enumeratePhysicalDevices(count, values, instance->dispatch);
				});
			if (enumerated.result != vk::Result::eSuccess)
			{
				return deviceFail("Vulkan physical device enumeration failed", enumerated.result);
			}

			const azo::vector<vk::PhysicalDevice> & physicals = enumerated.value;
			if (physicals.empty())
			{
				*error = rhi::error{
					.code	 = error_code::eNoCompatibleAdapter,
					.message = "no Vulkan physical devices found",
				};

				return nullptr;
			}

			std::uint32_t adapterIndex = 0;
			vk::PhysicalDevice phys;
			if (desc.preferredAdapterIndex != InvalidIndex && desc.preferredAdapterIndex < physicals.size())
			{
				adapterIndex = desc.preferredAdapterIndex;
				phys		 = azo::rhi::detail_rhi::at(physicals, adapterIndex);

				if (const char * refusal = vulkan_adapter_refusal(phys, instance->dispatch); refusal != nullptr)
				{
					*error = rhi::error{
						.code	 = error_code::eNoCompatibleAdapter,
						.message = refusal,
					};

					return nullptr;
				}

				for (const device_feature feature : desc.requiredFeatures)
				{
					if (!adapter_supports_feature(phys, instance->dispatch, feature))
					{
						*error = rhi::error{
							.code	 = error_code::eUnsupportedFeature,
							.message = required_feature_message(feature),
						};

						return nullptr;
					}
				}
			}
			else
			{
				int bestScore			  = -1;
				std::uint32_t usableCount = 0;
				const char * firstRefusal = nullptr;
				for (std::uint32_t i = 0; i < physicals.size(); ++i)
				{
					const vk::PhysicalDevice candidate = azo::rhi::detail_rhi::at(physicals, i);
					if (const char * refusal = vulkan_adapter_refusal(candidate, instance->dispatch); refusal != nullptr)
					{
						if (firstRefusal == nullptr)
						{
							firstRefusal = refusal;
						}

						continue;
					}

					++usableCount;

					if (!adapter_supports_all_features(candidate, instance->dispatch, desc.requiredFeatures))
					{
						continue;
					}

					int score = 0;
					if (desc.preferDiscreteGpu && candidate.getProperties(instance->dispatch).deviceType == vk::PhysicalDeviceType::eDiscreteGpu)
					{
						score += 1000;
					}

					for (const device_feature feature : desc.preferredFeatures)
					{
						if (adapter_supports_feature(candidate, instance->dispatch, feature))
						{
							++score;
						}
					}

					if (score > bestScore)
					{
						bestScore	 = score;
						adapterIndex = i;
						phys		 = candidate;
					}
				}

				if (!phys)
				{
					if (usableCount == 0)
					{
						*error = rhi::error{
							.code	 = error_code::eNoCompatibleAdapter,
							.message = firstRefusal,
						};

						return nullptr;
					}

					for (const device_feature feature : desc.requiredFeatures)
					{
						const bool anySupports = std::ranges::any_of(physicals,
							[feature, instance](vk::PhysicalDevice candidate) AZO_NOEXCEPT
							{
								return vulkan_adapter_refusal(candidate, instance->dispatch) == nullptr &&
									   adapter_supports_feature(candidate, instance->dispatch, feature);
							});

						if (!anySupports)
						{
							*error = rhi::error{
								.code	 = error_code::eUnsupportedFeature,
								.message = required_feature_message(feature),
							};

							return nullptr;
						}
					}

					*error = rhi::error{
						.code	 = error_code::eUnsupportedFeature,
						.message = "no Vulkan adapter satisfies the combination of required device features",
					};

					return nullptr;
				}
			}

			const azo::vector<vk::QueueFamilyProperties> qfs = query_queue_families(phys, instance->dispatch);
			std::uint32_t graphicsFamily					 = 0;
			for (std::uint32_t i = 0; i < qfs.size(); ++i)
			{
				if (can_back_graphics_queue(azo::rhi::detail_rhi::at(qfs, i).queueFlags))
				{
					graphicsFamily = i;
					break;
				}
			}

			const bool bindsSparse = static_cast<bool>(azo::rhi::detail_rhi::at(qfs, graphicsFamily).queueFlags & vk::QueueFlagBits::eSparseBinding);

			std::uint32_t computeFamily = graphicsFamily;
			std::uint32_t copyFamily	= graphicsFamily;
			for (std::uint32_t i = 0; i < qfs.size(); ++i)
			{
				const vk::QueueFlags flags = azo::rhi::detail_rhi::at(qfs, i).queueFlags;
				const bool graphics		   = static_cast<bool>(flags & vk::QueueFlagBits::eGraphics);
				const bool compute		   = static_cast<bool>(flags & vk::QueueFlagBits::eCompute);
				const bool transfer		   = static_cast<bool>(flags & vk::QueueFlagBits::eTransfer);

				if (compute && !graphics && computeFamily == graphicsFamily)
				{
					computeFamily = i;
				}

				if (transfer && !graphics && !compute && copyFamily == graphicsFamily)
				{
					copyFamily = i;
				}
			}

			api_version deviceVersion = config.block != nullptr ? config.block->deviceVersion : api_version{};
			if (deviceVersion.major == 0 && deviceVersion.minor == 0 && instance->apiVersion.major == 1 && instance->apiVersion.minor < 3)
			{
				deviceVersion = instance->apiVersion;
			}

			const auto [apiMajor, apiMinor]	 = resolve_api_version(deviceVersion);
			const std::uint32_t requestedApi = pack_vk_api_version(apiMajor, apiMinor);
			if (requestedApi > pack_vk_api_version(instance->apiVersion.major, instance->apiVersion.minor))
			{
				*error = rhi::error{
					.code	 = error_code::eUnsupportedFeature,
					.message = "requested Vulkan device version exceeds the instance's target version",
				};

				return nullptr;
			}

			if (apiMajor < 1 || (apiMajor == 1 && apiMinor < 2))
			{
				*error = rhi::error{
					.code	 = error_code::eUnsupportedFeature,
					.message = "Vulkan below 1.2 is not supported: the backend requires Vulkan 1.2 or newer",
				};

				return nullptr;
			}

			if (requestedApi > phys.getProperties(instance->dispatch).apiVersion)
			{
				*error = rhi::error{
					.code	 = error_code::eUnsupportedFeature,
					.message = "requested Vulkan version exceeds the adapter's supported version",
				};

				return nullptr;
			}

			const bool core13 = apiMajor > 1 || (apiMajor == 1 && apiMinor >= 3);

			const auto enumeratedExts = enumerate<vk::ExtensionProperties>(
				[&](std::uint32_t * count, vk::ExtensionProperties * values)
				{
					return phys.enumerateDeviceExtensionProperties(nullptr, count, values, instance->dispatch);
				});
			if (enumeratedExts.result != vk::Result::eSuccess)
			{
				return deviceFail("Vulkan device extension enumeration failed", enumeratedExts.result);
			}

			const azo::vector<vk::ExtensionProperties> & availableExts = enumeratedExts.value;
			const auto hasExt										   = [&availableExts](const char * name) AZO_NOEXCEPT
			{
				return std::ranges::any_of(availableExts,
					[name](const vk::ExtensionProperties & ep)
					{
						return std::strcmp(ep.extensionName, name) == 0;
					});
			};

			const bool adapterHasDynamicRendering = core13 || hasExt(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
			bool useDynamicRendering			  = false;
			switch (config.block != nullptr ? config.block->renderingLowering : native::vulkan_rendering_lowering::eAutomatic)
			{
			case native::vulkan_rendering_lowering::eRenderPassObjects: useDynamicRendering = false; break;
			case native::vulkan_rendering_lowering::eAutomatic:			useDynamicRendering = adapterHasDynamicRendering; break;
			case native::vulkan_rendering_lowering::eDynamicRendering:
				if (!adapterHasDynamicRendering)
				{
					*error = rhi::error{
						.code	 = error_code::eUnsupportedFeature,
						.message = "dynamic rendering was required but the adapter does not support it",
					};

					return nullptr;
				}

				useDynamicRendering = true;
				break;
			}

			azo::vector<const char *> deviceExts{ VK_KHR_SWAPCHAIN_EXTENSION_NAME };
			if (hasExt("VK_KHR_portability_subset"))
			{
				deviceExts.push_back("VK_KHR_portability_subset");
			}

			if (!core13)
			{
				if (!hasExt(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME))
				{
					*error = rhi::error{
						.code	 = error_code::eUnsupportedFeature,
						.message = "Vulkan below 1.3 requires VK_KHR_synchronization2",
					};

					return nullptr;
				}

				deviceExts.push_back(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);
				if (useDynamicRendering)
				{
					deviceExts.push_back(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
				}
			}

			const bool hasCalibratedTimestamps = hasExt(VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME);
			if (hasCalibratedTimestamps)
			{
				deviceExts.push_back(VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME);
			}

			const bool hasExternalMemoryFd = hasExt(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME);
			if (hasExternalMemoryFd)
			{
				deviceExts.push_back(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME);
			}

			const bool hasExternalSemaphoreFd = hasExt(VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME);
			if (hasExternalSemaphoreFd)
			{
				deviceExts.push_back(VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME);
			}

			bool hasExternalMemoryWin32	   = false;
			bool hasExternalSemaphoreWin32 = false;
#ifdef VK_USE_PLATFORM_WIN32_KHR
			hasExternalMemoryWin32 = hasExt(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME);
			if (hasExternalMemoryWin32)
			{
				deviceExts.push_back(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME);
			}

			hasExternalSemaphoreWin32 = hasExt(VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME);
			if (hasExternalSemaphoreWin32)
			{
				deviceExts.push_back(VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME);
			}
#endif

			const bool hasConservativeRaster		  = hasExt(VK_EXT_CONSERVATIVE_RASTERIZATION_EXTENSION_NAME);
			conservative_raster_tier conservativeTier = conservative_raster_tier::eNone;
			if (hasConservativeRaster)
			{
				deviceExts.push_back(VK_EXT_CONSERVATIVE_RASTERIZATION_EXTENSION_NAME);

				vk::PhysicalDeviceConservativeRasterizationPropertiesEXT conservativeProps{};
				vk::PhysicalDeviceProperties2 props2{};
				props2.pNext = &conservativeProps;
				phys.getProperties2(&props2, instance->dispatch);

				conservativeTier = conservative_raster_tier::eBasic;
				if (conservativeProps.degenerateTrianglesRasterized == 0u)
				{
					conservativeTier = conservativeProps.fullyCoveredFragmentShaderInputVariable != 0u ? conservative_raster_tier::eInnerCoverage
																									   : conservative_raster_tier::eDegenerateCulling;
				}
			}

			const bool adapterHasUnifiedLayouts = hasExt(VK_KHR_UNIFIED_IMAGE_LAYOUTS_EXTENSION_NAME);
			bool unifiedImageLayouts			= false;
			if (adapterHasUnifiedLayouts)
			{
				vk::PhysicalDeviceUnifiedImageLayoutsFeaturesKHR supportedUnified{};
				vk::PhysicalDeviceFeatures2 unifiedProbe{};
				unifiedProbe.pNext = &supportedUnified;
				phys.getFeatures2(&unifiedProbe, instance->dispatch);
				unifiedImageLayouts = static_cast<bool>(supportedUnified.unifiedImageLayouts);
			}

			if (unifiedImageLayouts)
			{
				deviceExts.push_back(VK_KHR_UNIFIED_IMAGE_LAYOUTS_EXTENSION_NAME);
			}

			if (config.block != nullptr)
			{
				for (const char * extra : config.block->deviceExtensions)
				{
					if (extra == nullptr)
					{
						continue;
					}

					if (!hasExt(extra))
					{
						*error = rhi::error{
							.code	 = error_code::eUnsupportedFeature,
							.message = "a device extension named in the Vulkan configuration block is not supported by the adapter",
						};

						return nullptr;
					}

					const bool alreadyEnabled = std::ranges::any_of(deviceExts,
						[extra](const char * name) AZO_NOEXCEPT
						{
							return std::strcmp(name, extra) == 0;
						});
					if (!alreadyEnabled)
					{
						deviceExts.push_back(extra);
					}
				}
			}

			vk::PhysicalDeviceVulkan12Features supported12{};
			vk::PhysicalDeviceFeatures2 supportedFeatures2{};
			supportedFeatures2.pNext = &supported12;
			phys.getFeatures2(&supportedFeatures2, instance->dispatch);
			const bool bindless = static_cast<bool>(supported12.runtimeDescriptorArray) &&
								  static_cast<bool>(supported12.shaderSampledImageArrayNonUniformIndexing) &&
								  static_cast<bool>(supported12.descriptorBindingPartiallyBound);

			const bool shaderFloat16 = static_cast<bool>(supported12.shaderFloat16);

			const bool scalarBlockLayout = static_cast<bool>(supported12.scalarBlockLayout);

			const bool drawIndirectCount = static_cast<bool>(supported12.drawIndirectCount);

			vk::PhysicalDeviceFeatures2 features2;
			vk::PhysicalDeviceVulkan13Features features13;
			vk::PhysicalDeviceVulkan12Features features12;
			vk::PhysicalDeviceVulkan11Features features11;
			vk::PhysicalDeviceDynamicRenderingFeatures dynamicRenderingFeatures;
			vk::PhysicalDeviceSynchronization2Features sync2Features;
			vk::PhysicalDeviceUnifiedImageLayoutsFeaturesKHR unifiedLayoutFeatures;

			if (core13)
			{
				features12.timelineSemaphore = VK_TRUE;
				features13.dynamicRendering	 = useDynamicRendering ? VK_TRUE : VK_FALSE;
				features13.synchronization2	 = VK_TRUE;
				features13.pNext			 = &features12;
				features2.pNext				 = &features13;
			}
			else
			{
				sync2Features.synchronization2 = VK_TRUE;
				features12.timelineSemaphore   = VK_TRUE;
				sync2Features.pNext			   = &features12;

				if (useDynamicRendering)
				{
					dynamicRenderingFeatures.dynamicRendering = VK_TRUE;
					dynamicRenderingFeatures.pNext			  = &sync2Features;
					features2.pNext							  = &dynamicRenderingFeatures;
				}
				else
				{
					features2.pNext = &sync2Features;
				}
			}

			features12.pNext = &features11;

			portability_subset_features portabilityFeatures{};
			if (query_portability_subset_features(phys, instance->dispatch, portabilityFeatures))
			{
				portabilityFeatures.pNext = features11.pNext;
				features11.pNext		  = &portabilityFeatures;
			}

			if (unifiedImageLayouts)
			{
				unifiedLayoutFeatures.unifiedImageLayouts = VK_TRUE;
				unifiedLayoutFeatures.pNext				  = features11.pNext;
				features11.pNext						  = &unifiedLayoutFeatures;
			}

			if (bindless)
			{
				features12.runtimeDescriptorArray					 = VK_TRUE;
				features12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
				features12.descriptorBindingPartiallyBound			 = VK_TRUE;
			}

			if (shaderFloat16)
			{
				features12.shaderFloat16 = VK_TRUE;
			}

			if (scalarBlockLayout)
			{
				features12.scalarBlockLayout = VK_TRUE;
			}

			if (drawIndirectCount)
			{
				features12.drawIndirectCount = VK_TRUE;
			}

			vk::PhysicalDeviceFeatures enabledFeatures{};
			for (const device_feature feature : desc.requiredFeatures)
			{
				enable_feature_bit(enabledFeatures, features11, feature);
			}

			for (const device_feature feature : desc.preferredFeatures)
			{
				if (adapter_supports_feature(phys, instance->dispatch, feature))
				{
					enable_feature_bit(enabledFeatures, features11, feature);
				}
			}

			features2.features = enabledFeatures;

			const queue_plan plan = plan_queues(desc.queues);
			if (plan.computeDedicated && plan.computeCount > 0 && computeFamily == graphicsFamily)
			{
				*error = rhi::error{
					.code	 = error_code::eUnsupportedFeature,
					.message = "a dedicated compute queue was required but the adapter has no dedicated compute family",
				};

				return nullptr;
			}

			if (plan.copyDedicated && plan.copyCount > 0 && copyFamily == graphicsFamily)
			{
				*error = rhi::error{
					.code	 = error_code::eUnsupportedFeature,
					.message = "a dedicated copy queue was required but the adapter has no dedicated transfer family",
				};

				return nullptr;
			}

			struct family_queues final
			{
				std::uint32_t family = 0;
				std::uint32_t count	 = 0;
				std::uint32_t cursor = 0;
			};

			azo::vector<family_queues> families;
			const auto familySlot = [&families](std::uint32_t family) AZO_NOEXCEPT -> family_queues *
			{
				for (family_queues & entry : families)
				{
					if (entry.family == family)
					{
						return &entry;
					}
				}

				return nullptr;
			};
			const auto addRequest = [&](std::uint32_t family, std::uint32_t requested)
			{
				if (requested == 0)
				{
					return;
				}

				if (family_queues * entry = familySlot(family))
				{
					entry->count += requested;
					return;
				}

				families.push_back(family_queues{
					.family = family,
					.count	= requested,
				});
			};
			addRequest(graphicsFamily, plan.graphicsCount);
			addRequest(computeFamily, plan.computeCount);
			addRequest(copyFamily, plan.copyCount);

			std::uint32_t maxQueuesPerFamily = 1;
			for (family_queues & entry : families)
			{
				entry.count		   = std::min(entry.count, azo::rhi::detail_rhi::at(qfs, entry.family).queueCount);
				maxQueuesPerFamily = std::max(maxQueuesPerFamily, entry.count);
			}

			const azo::vector<float> queuePriorities(maxQueuesPerFamily, 1.0f);
			azo::vector<vk::DeviceQueueCreateInfo> queueInfos;
			queueInfos.reserve(families.size());
			for (const family_queues & entry : families)
			{
				queueInfos.push_back(vk::DeviceQueueCreateInfo({}, entry.family, entry.count, queuePriorities.data()));
			}

			vk::DeviceCreateInfo deviceInfo;
			deviceInfo.setQueueCreateInfos(queueInfos);
			deviceInfo.setPEnabledExtensionNames(deviceExts);
			deviceInfo.pNext = &features2;

			std::unique_ptr<vulkan_device> record{ new (std::nothrow) vulkan_device() };
			if (record == nullptr)
			{
				*error = rhi::error{
					.code	 = error_code::eOutOfHostMemory,
					.message = "Vulkan device allocation failed",
				};

				return nullptr;
			}

			const bool sharesExternally	   = hasExternalMemoryFd || hasExternalMemoryWin32 || hasExternalSemaphoreFd || hasExternalSemaphoreWin32;
			record->object				   = sharesExternally ? publishing_object<published<core_device_api, &core_device_block>,
																	published<present_api, &present_block>,
																	published<placed_memory_api, &placed_memory_block>,
																	published<query_api, &query_block>,
																	published<pipeline_cache_api, &pipeline_cache_block>,
																	published<residency_api, &residency_block>,
																	published<resource_introspection_api, &resource_introspection_block>,
																	published<adoption_api, &adoption_block>,
																	published<external_sharing_api, &external_sharing_block>>()
															  : publishing_object<published<core_device_api, &core_device_block>,
																	published<present_api, &present_block>,
																	published<placed_memory_api, &placed_memory_block>,
																	published<query_api, &query_block>,
																	published<pipeline_cache_api, &pipeline_cache_block>,
																	published<residency_api, &residency_block>,
																	published<resource_introspection_api, &resource_introspection_block>,
																	published<adoption_api, &adoption_block>>();
			record->externalMemoryFd	   = hasExternalMemoryFd;
			record->externalMemoryWin32	   = hasExternalMemoryWin32;
			record->externalSemaphoreFd	   = hasExternalSemaphoreFd;
			record->externalSemaphoreWin32 = hasExternalSemaphoreWin32;
			record->instance			   = instance->instance;
			record->instanceWrapper		   = instance;
			record->phys				   = phys;

			record->dispatch = instance->dispatch;

			const auto createdDevice = phys.createDevice(deviceInfo, nullptr, record->dispatch);
			if (createdDevice.result != vk::Result::eSuccess)
			{
				return deviceFail("Vulkan device creation failed", createdDevice.result);
			}

			record->device					  = createdDevice.value;
			record->graphicsFamily			  = graphicsFamily;
			record->computeFamily			  = computeFamily;
			record->copyFamily				  = copyFamily;
			record->graphicsFamilyBindsSparse = bindsSparse;
			record->validation				  = desc.validation;
			record->debugUtils				  = instance->debugUtils;
			record->debugNames				  = desc.enableDebugNames;
			record->debugLabels				  = desc.enableDebugLabels;
			record->apiVersionMajor			  = apiMajor;
			record->apiVersionMinor			  = apiMinor;
			record->coreVk13				  = core13;
			record->dynamicRendering		  = useDynamicRendering;
			record->unifiedImageLayouts		  = unifiedImageLayouts;

			std::uint32_t deviceTag = 0;
			if (!detail_rhi::acquire_device_tag(deviceTag))
			{
				*error = rhi::error{
					.code	 = error_code::eOutOfHostMemory,
					.message = "no device tag is available, too many devices are alive at once",
				};

				return nullptr;
			}

			record->deviceTag = deviceTag;

			auto tagGuard = make_scope_exit(
				[deviceTag] AZO_NOEXCEPT
				{
					detail_rhi::release_device_tag(deviceTag);
				});

			record->bufferSlots.rebind(deviceTag);
			record->pipelineLayoutSlots.rebind(deviceTag);
			record->graphicsPipelineSlots.rebind(deviceTag);
			record->computePipelineSlots.rebind(deviceTag);
			record->timelineSlots.rebind(deviceTag);
			record->queryPoolSlots.rebind(deviceTag);
			record->samplerSlots.rebind(deviceTag);
			record->descriptorSetLayoutSlots.rebind(deviceTag);
			record->heapSlots.rebind(deviceTag);
			record->pipelineCacheSlots.rebind(deviceTag);
			record->binarySemaphoreSlots.rebind(deviceTag);
			record->textureSlots.rebind(deviceTag);
			record->textureViewSlots.rebind(deviceTag);
			record->descriptorSetSlots.rebind(deviceTag);

			record->dispatch.init(record->device);

			VULKAN_HPP_DEFAULT_DISPATCHER.init(record->device);

			const auto assignQueues = [&](azo::vector<vk::Queue> & out, std::uint32_t family, std::uint32_t requested)
			{
				if (requested == 0)
				{
					return;
				}

				family_queues * entry	  = familySlot(family);
				const std::uint32_t avail = (entry->cursor < entry->count) ? std::min(requested, entry->count - entry->cursor) : 0;
				if (avail == 0)
				{
					out.push_back(record->device.getQueue(family, 0, record->dispatch));
					return;
				}

				for (std::uint32_t i = 0; i < avail; ++i)
				{
					out.push_back(record->device.getQueue(family, entry->cursor + i, record->dispatch));
				}

				entry->cursor += avail;
			};
			assignQueues(record->graphicsQueues, graphicsFamily, plan.graphicsCount);
			assignQueues(record->computeQueues, computeFamily, plan.computeCount);
			assignQueues(record->copyQueues, copyFamily, plan.copyCount);

			if (record->graphicsQueues.size() < plan.graphicsCount || record->computeQueues.size() < plan.computeCount ||
				record->copyQueues.size() < plan.copyCount)
			{
				*error = rhi::error{
					.code	 = error_code::eUnsupportedFeature,
					.message = "the adapter cannot supply the requested minimum number of queues for a queue type",
				};

				return nullptr;
			}

			record->caps.graphicsQueueCount		   = static_cast<std::uint32_t>(record->graphicsQueues.size());
			record->caps.computeQueueCount		   = static_cast<std::uint32_t>(record->computeQueues.size());
			record->caps.copyQueueCount			   = static_cast<std::uint32_t>(record->copyQueues.size());
			record->caps.hasDedicatedComputeQueue  = !record->computeQueues.empty() && computeFamily != graphicsFamily;
			record->caps.hasDedicatedTransferQueue = !record->copyQueues.empty() && copyFamily != graphicsFamily;

			// Pool-allocated command buffers have no command queue capacity limit.
			record->caps.maxOpenCommandListsPerQueue = UnlimitedOpenCommandLists;

			// begin records no usage flags. A drained buffer stays executable and may be submitted again.
			record->caps.supportsCommandListResubmit = true;

			if (!build_submit_timelines(record.get(), error))
			{
				return nullptr;
			}

			VmaVulkanFunctions vmaFns{};
			vmaFns.vkGetInstanceProcAddr = record->dispatch.vkGetInstanceProcAddr;
			vmaFns.vkGetDeviceProcAddr	 = record->dispatch.vkGetDeviceProcAddr;

			VmaAllocatorCreateInfo allocatorInfo{};
			allocatorInfo.physicalDevice   = phys;
			allocatorInfo.device		   = record->device;
			allocatorInfo.instance		   = instance->instance;
			allocatorInfo.vulkanApiVersion = requestedApi;
			allocatorInfo.pVulkanFunctions = &vmaFns;
#ifdef AZOTH_RHI_ENABLE_PROFILING
			constexpr VmaDeviceMemoryCallbacks memoryCallbacks
			{
				.pfnAllocate =
					[](VmaAllocator, uint32_t, VkDeviceMemory memory, VkDeviceSize size, void *)
				{
					AZO_RHI_PROFILE_ALLOC(static_cast<void *>(memory), size, "GPU");
				},
				.pfnFree =
					[](VmaAllocator, uint32_t, VkDeviceMemory memory, VkDeviceSize, void *)
				{
					AZO_RHI_PROFILE_FREE(static_cast<void *>(memory), "GPU");
				},
				.pUserData = nullptr,
			};

			allocatorInfo.pDeviceMemoryCallbacks = &memoryCallbacks;
#endif

			if (const VkResult allocated = vmaCreateAllocator(&allocatorInfo, &record->allocator); allocated != VK_SUCCESS)
			{
				fail_allocation(error, "vmaCreateAllocator failed", static_cast<vk::Result>(allocated));
				return nullptr;
			}

			const auto propsChain =
				phys.getProperties2<vk::PhysicalDeviceProperties2, vk::PhysicalDeviceDriverProperties, vk::PhysicalDeviceIDProperties>(record->dispatch);
			const vk::PhysicalDeviceProperties & props = propsChain.get<vk::PhysicalDeviceProperties2>().properties;
			const auto & driverProps				   = propsChain.get<vk::PhysicalDeviceDriverProperties>();
			const vk::PhysicalDeviceLimits & limits	   = props.limits;
			const vk::PhysicalDeviceFeatures feats	   = phys.getFeatures(record->dispatch);

			record->adapterName		 = azo::string(props.deviceName.data());
			record->driverInfo		 = azo::string(driverProps.driverInfo.data());
			record->driverVersionStr = format_vulkan_driver_version(map_driver_id(driverProps.driverID), props.driverVersion);

			std::uint64_t deviceLocalBytes					  = 0;
			const vk::PhysicalDeviceMemoryProperties memProps = phys.getMemoryProperties(record->dispatch);
			for (std::uint32_t i = 0; i < memProps.memoryHeapCount; ++i)
			{
				const vk::MemoryHeap & heap = azo::rhi::detail_rhi::at(memProps.memoryHeaps, i);
				if (static_cast<bool>(heap.flags & vk::MemoryHeapFlagBits::eDeviceLocal))
				{
					deviceLocalBytes += heap.size;
				}
			}

			record->adapter.type					  = map_adapter_type(props.deviceType);
			record->adapter.apiId					  = vulkan_api::Id;
			record->adapter.adapterIndex			  = adapterIndex;
			record->adapter.vendorId				  = props.vendorID;
			record->adapter.deviceId				  = props.deviceID;
			record->adapter.dedicatedVideoMemoryBytes = deviceLocalBytes;
			record->adapter.unifiedMemoryArchitecture =
				props.deviceType == vk::PhysicalDeviceType::eIntegratedGpu || props.deviceType == vk::PhysicalDeviceType::eCpu;
			record->adapter.name			 = record->adapterName.c_str();
			record->adapter.driverId		 = map_driver_id(driverProps.driverID);
			record->adapter.driverVersionRaw = props.driverVersion;
			record->adapter.driverVersion	 = record->driverVersionStr.c_str();
			record->adapter.driverInfo		 = record->driverInfo.c_str();
			fill_adapter_identity(record->adapter, propsChain.get<vk::PhysicalDeviceIDProperties>());

			record->caps.apiId		= vulkan_api::Id;
			record->caps.apiVersion = api_version{
				.major = apiMajor,
				.minor = apiMinor,
			};

			record->caps.supportsTimelineSync = static_cast<bool>(supported12.timelineSemaphore);

			record->caps.reportsValidationMessageCounts	   = instance != nullptr && static_cast<bool>(instance->debugMessenger);
			record->caps.supportsIndirectCount			   = drawIndirectCount;
			record->caps.supportsScaledBlit				   = true;
			record->caps.supportsDynamicBufferOffsets	   = true;
			record->caps.supportsMultiDrawIndirect		   = static_cast<bool>(enabledFeatures.multiDrawIndirect);
			record->caps.supportsDrawIndirectFirstInstance = static_cast<bool>(enabledFeatures.drawIndirectFirstInstance);
			record->caps.supportsShaderDrawParameters	   = static_cast<bool>(features11.shaderDrawParameters);
			record->caps.supportsShaderFloat16			   = shaderFloat16;
			record->caps.supportsScalarBlockLayout		   = scalarBlockLayout;
			record->caps.bindingTier					   = bindless ? binding_tier::eUnbounded : binding_tier::eBasic;
			record->caps.supportsPartiallyBoundDescriptors = bindless;
			record->caps.supportsUpdateAfterBind		   = static_cast<bool>(supported12.descriptorBindingSampledImageUpdateAfterBind);
			vk::TimeDomainEXT calibrationHostDomain		   = vk::TimeDomainEXT::eDevice;
			record->caps.supportsTimestampCalibration	= hasCalibratedTimestamps && vulkan_calibration_domains(phys, record->dispatch, calibrationHostDomain);
			record->caps.maxBindlessSampledTextures		= bindless ? limits.maxPerStageDescriptorSampledImages : 0u;
			record->caps.maxBindlessStorageBuffers		= bindless ? limits.maxPerStageDescriptorStorageBuffers : 0u;
			record->caps.maxSamplerDescriptors			= bindless ? limits.maxPerStageDescriptorSamplers : 0u;
			record->caps.supportsTimestampQueries		= static_cast<bool>(limits.timestampComputeAndGraphics);
			record->caps.supportsTimestampWritesInScope = record->caps.supportsTimestampQueries;
			// Within one submission, a timestamp write that happens after another can read lower only on counter wraparound.
			// https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdWriteTimestamp2.html
			record->caps.supportsOrderedTimestamps		   = record->caps.supportsTimestampQueries;
			record->caps.supportsAnisotropy				   = static_cast<bool>(enabledFeatures.samplerAnisotropy);
			record->caps.supportsIndependentBlend		   = static_cast<bool>(enabledFeatures.independentBlend);
			record->caps.supportsTextureViewSwizzle		   = adapter_supports_view_swizzle(phys, record->dispatch);
			record->caps.supportsCubeArrays				   = static_cast<bool>(enabledFeatures.imageCubeArray);
			record->caps.supportsSamplerLodBias			   = adapter_supports_sampler_lod_bias(phys, record->dispatch);
			record->caps.minSamplerLodBias				   = record->caps.supportsSamplerLodBias ? -limits.maxSamplerLodBias : 0.0f;
			record->caps.maxSamplerLodBias				   = record->caps.supportsSamplerLodBias ? limits.maxSamplerLodBias : 0.0f;
			record->caps.supportsMultiPlanarFormats		   = adapter_supports_multi_planar_formats(phys, record->dispatch);
			record->caps.supportsSamplerYcbcrConversion	   = static_cast<bool>(features11.samplerYcbcrConversion) && record->caps.supportsMultiPlanarFormats;
			record->caps.supportsDepthBounds			   = static_cast<bool>(feats.depthBounds);
			record->caps.supportsPipelineStatisticsQueries = static_cast<bool>(feats.pipelineStatisticsQuery);
			record->caps.conservativeRasterTier			   = conservativeTier;
			record->caps.shaderBinaryFormat				   = shader_binary_format::eSpirV;
			record->caps.sparseTier						   = sparse_tier::eNone;
			if ((enabledFeatures.sparseBinding != 0u) && (enabledFeatures.sparseResidencyBuffer != 0u) && record->graphicsFamilyBindsSparse)
			{
				record->caps.sparseTier = sparse_tier::eBuffers;
				if (enabledFeatures.sparseResidencyImage2D != 0u)
				{
					record->caps.sparseTier = (enabledFeatures.sparseResidencyImage3D != 0u) ? sparse_tier::eResidentVolumes : sparse_tier::eResidentTextures;
				}
			}

			if (record->caps.sparseTier > sparse_tier::eNone)
			{
				vk::BufferCreateInfo probe{};
				probe.size	= 1;
				probe.usage = vk::BufferUsageFlagBits::eTransferDst;
				probe.flags = vk::BufferCreateFlagBits::eSparseBinding | vk::BufferCreateFlagBits::eSparseResidency;

				const auto probed = record->device.createBuffer(probe, nullptr, record->dispatch);
				if (probed.result == vk::Result::eSuccess)
				{
					record->caps.sparseTileSizeBytes = record->device.getBufferMemoryRequirements(probed.value, record->dispatch).alignment;
					record->device.destroyBuffer(probed.value, nullptr, record->dispatch);
				}
			}

			record->caps.maxColorAttachments = limits.maxColorAttachments;
			record->caps.maxRenderTargets	 = limits.maxColorAttachments;

			record->caps.maxDescriptorsPerSet				= std::min({
				limits.maxDescriptorSetSamplers,
				limits.maxDescriptorSetUniformBuffers,
				limits.maxDescriptorSetStorageBuffers,
				limits.maxDescriptorSetSampledImages,
				limits.maxDescriptorSetStorageImages,
			});
			record->caps.maxDescriptorSets					= limits.maxBoundDescriptorSets;
			record->caps.maxPushConstantBytes				= limits.maxPushConstantsSize;
			record->caps.maxVertexBindings					= limits.maxVertexInputBindings;
			record->caps.maxVertexAttributes				= limits.maxVertexInputAttributes;
			record->caps.maxViewports						= limits.maxViewports;
			record->caps.maxTextureDimension1D				= limits.maxImageDimension1D;
			record->caps.maxTextureDimension2D				= limits.maxImageDimension2D;
			record->caps.maxTextureDimension3D				= limits.maxImageDimension3D;
			record->caps.maxTextureArrayLayers				= limits.maxImageArrayLayers;
			record->caps.minUniformBufferOffsetAlignment	= limits.minUniformBufferOffsetAlignment;
			record->caps.minStorageBufferOffsetAlignment	= limits.minStorageBufferOffsetAlignment;
			record->caps.minTexelBufferOffsetAlignment		= limits.minTexelBufferOffsetAlignment;
			record->caps.optimalBufferCopyOffsetAlignment	= limits.optimalBufferCopyOffsetAlignment;
			record->caps.optimalBufferCopyRowPitchAlignment = limits.optimalBufferCopyRowPitchAlignment;
			record->caps.timestampPeriodNanoseconds			= limits.timestampPeriod;
			record->caps.timestampValidBits					= azo::rhi::detail_rhi::at(qfs, graphicsFamily).timestampValidBits;

			vulkan_device * raw = record.get();

			if (!detail_rhi::try_push_back(owner.devices, std::move(record)))
			{
				*error = rhi::error{
					.code	 = error_code::eOutOfHostMemory,
					.message = "Vulkan device allocation failed",
				};

				return nullptr;
			}

			tagGuard.release();
			return raw;
		}

		namespace
		{
			[[nodiscard]] bool instance_still_used(const vulkan_backend_owner & owner, const vulkan_instance * instance) AZO_NOEXCEPT
			{
				for (const std::unique_ptr<vulkan_device> & device : owner.devices)
				{
					if (device->instanceWrapper == instance)
					{
						return true;
					}
				}

				return false;
			}
		} // namespace

		void vulkan_destroy_device(void * impl) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.destroyDevice");
			vulkan_backend_owner & owner = backend_owner();

			vulkan_instance * owningInstance = nullptr;
			std::uint32_t releasedTag		 = 0;
			bool stalled					 = false;
			for (const std::unique_ptr<vulkan_device> & device : owner.devices)
			{
				if (device.get() == impl)
				{
					owningInstance = device->instanceWrapper;
					releasedTag	   = device->deviceTag;
					stalled		   = static_cast<bool>(device->device) && !device->drain_submit_timelines();
					break;
				}
			}

			// Undrained work may still use these. Leak the device and instance records and keep the tag.
			if (stalled)
			{
				auto * record = static_cast<vulkan_device *>(impl);
				record->report_teardown_stall();

				for (std::unique_ptr<vulkan_device> & device : owner.devices)
				{
					if (device.get() == impl)
					{
						AZO_DISCARD(device.release());
						break;
					}
				}

				azo::erase_if(owner.devices,
					[](const std::unique_ptr<vulkan_device> & device)
					{
						return device == nullptr;
					});

				if (owningInstance != nullptr && !instance_still_used(owner, owningInstance))
				{
					for (std::unique_ptr<vulkan_instance> & instance : owner.instances)
					{
						if (instance.get() == owningInstance)
						{
							AZO_DISCARD(instance.release());
							break;
						}
					}

					azo::erase_if(owner.instances,
						[](const std::unique_ptr<vulkan_instance> & instance)
						{
							return instance == nullptr;
						});
				}

				return;
			}

			azo::erase_if(owner.devices,
				[impl](const std::unique_ptr<vulkan_device> & device)
				{
					return device.get() == impl;
				});
			detail_rhi::release_device_tag(releasedTag);

			if ((owningInstance != nullptr) && (!instance_still_used(owner, owningInstance)))

			{
				azo::erase_if(owner.instances,
					[owningInstance](const std::unique_ptr<vulkan_instance> & instance)
					{
						return instance.get() == owningInstance;
					});
			}
		}

		void vulkan_destroy_instance(void * impl) AZO_NOEXCEPT
		{
			vulkan_backend_owner & owner = backend_owner();
			azo::erase_if(owner.instances,
				[impl](const std::unique_ptr<vulkan_instance> & instance)
				{
					return instance.get() == impl;
				});
		}

		bool succeed(rhi::error * error) AZO_NOEXCEPT
		{
			if (error != nullptr)
			{
				*error = {};
			}

			return true;
		}

		bool fail(rhi::error * error, error_code code, const char * message) AZO_NOEXCEPT
		{
			if (error != nullptr)
			{
				*error = rhi::error{
					.code	 = code,
					.message = message,
				};
			}

			return false;
		}

		bool fail_native(rhi::error * error, const char * message, vk::Result result) AZO_NOEXCEPT
		{
			error_code code = error_code::eNativeApiError;
			switch (result)
			{
			case vk::Result::eErrorDeviceLost:		  code = error_code::eDeviceLost; break;
			case vk::Result::eErrorOutOfHostMemory:	  code = error_code::eOutOfHostMemory; break;
			case vk::Result::eErrorOutOfDeviceMemory: code = error_code::eOutOfDeviceMemory; break;
			default:								  break;
			}

			if (error != nullptr)
			{
				*error = rhi::error{
					.code		= code,
					.nativeCode = std::to_underlying(result),
					.message	= message,
				};
			}

			return false;
		}

		bool fail_allocation(rhi::error * error, const char * message, vk::Result result) AZO_NOEXCEPT
		{
			return fail_native(error, message, result);
		}

		graphics_api_id vulkan_device_api_id([[maybe_unused]] void * impl) AZO_NOEXCEPT
		{
			return vulkan_api::Id;
		}

		std::string_view vulkan_device_api_name([[maybe_unused]] void * impl) AZO_NOEXCEPT
		{
			return vulkan_api::DisplayName;
		}

		const device_caps & vulkan_device_caps(void * impl) AZO_NOEXCEPT
		{
			return static_cast<vulkan_device *>(impl)->caps;
		}

		const adapter_info & vulkan_device_adapter_info(void * impl) AZO_NOEXCEPT
		{
			return static_cast<vulkan_device *>(impl)->adapter;
		}

		validation_message_counts vulkan_device_validation_message_counts(void * impl) AZO_NOEXCEPT
		{
			const vulkan_instance * inst = static_cast<vulkan_device *>(impl)->instanceWrapper;
			if (inst == nullptr)
			{
				return {};
			}

			return validation_message_counts{
				.errors	  = inst->validationErrors.load(std::memory_order_relaxed),
				.warnings = inst->validationWarnings.load(std::memory_order_relaxed),
			};
		}

		bool vulkan_get_texture_info(void * impl, const texture_handle texture, texture_info * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.getTextureInfo");
			auto * device = static_cast<vulkan_device *>(impl);

			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "getTextureInfo output pointer is null");
			}

			const texture_slot * const slot = device->textureSlots.resolve(texture, false);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "getTextureInfo names a texture this device did not create");
			}

			if (slot->lifetime == slot_lifetime::eSwapchainBorrowed)
			{
				return fail(error, error_code::eUnsupportedFeature, "a swapchain back buffer has no texture description; ask the swapchain instead");
			}

			VmaAllocationInfo allocationInfo{};
			if (slot->allocation != nullptr)
			{
				vmaGetAllocationInfo(device->allocator, slot->allocation, &allocationInfo);
			}

			*out = texture_info{
				.desc			= slot->desc,
				.allocationSize = allocationInfo.size,
			};

			return true;
		}

		bool vulkan_get_buffer_info(void * impl, const buffer_handle buffer, buffer_info * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.getBufferInfo");
			auto * device = static_cast<vulkan_device *>(impl);

			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "getBufferInfo output pointer is null");
			}

			const buffer_slot * const slot = device->bufferSlots.resolve(buffer, false);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "getBufferInfo names a buffer this device did not create");
			}

			VmaAllocationInfo allocationInfo{};
			if (slot->allocation != nullptr)
			{
				vmaGetAllocationInfo(device->allocator, slot->allocation, &allocationInfo);
			}

			memory_access access = memory_access::eGpuOnly;
			if (slot->hostVisible)
			{
				access = slot->coherent ? memory_access::eCpuVisibleCoherent : memory_access::eCpuVisible;
			}

			*out = buffer_info{
				.desc			= slot->desc,
				.allocationSize = allocationInfo.size,
				.memoryAccess	= access,
			};

			return true;
		}

		format_support vulkan_device_format_support(void * impl, rhi::format format) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.formatSupport");
			const vk::Format vkFormat = map_format(format);
			if (format == format::eUndefined || vkFormat == vk::Format::eUndefined)
			{
				return format_support{ .format = format };
			}

			const auto * device					 = static_cast<const vulkan_device *>(impl);
			const vk::FormatProperties props	 = device->phys.getFormatProperties(vkFormat, device->dispatch);
			const vk::FormatFeatureFlags optimal = props.optimalTilingFeatures;
			const auto has						 = [optimal](vk::FormatFeatureFlagBits bit) AZO_NOEXCEPT
			{
				return static_cast<bool>(optimal & bit);
			};

			return format_support{
				.format					= format,
				.sampled				= has(vk::FormatFeatureFlagBits::eSampledImage),
				.storage				= has(vk::FormatFeatureFlagBits::eStorageImage),
				.colorAttachment		= has(vk::FormatFeatureFlagBits::eColorAttachment),
				.depthStencilAttachment = has(vk::FormatFeatureFlagBits::eDepthStencilAttachment),
				.copySrc				= has(vk::FormatFeatureFlagBits::eTransferSrc),
				.copyDst				= has(vk::FormatFeatureFlagBits::eTransferDst),
				.linearFiltering		= has(vk::FormatFeatureFlagBits::eSampledImageFilterLinear),
				.blendable				= has(vk::FormatFeatureFlagBits::eColorAttachmentBlend),
				.blitSrc				= has(vk::FormatFeatureFlagBits::eBlitSrc),
				.blitDst				= has(vk::FormatFeatureFlagBits::eBlitDst),
			};
		}

		void name_vulkan_object(const vulkan_device * device, vk::ObjectType type, std::uint64_t handle, c_string name) AZO_NOEXCEPT
		{
			if (!device->debugNames || !device->debugUtils || name == nullptr || *name == '\0' || handle == 0)
			{
				return;
			}

			AZO_DISCARD(device->device.setDebugUtilsObjectNameEXT(vk::DebugUtilsObjectNameInfoEXT(type, handle, name), device->dispatch));
		}

		namespace
		{
			[[nodiscard]] buffer_handle vulkan_create_sparse_buffer(vulkan_device * device, const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
			{
				AZO_RHI_PROFILE_ZONE("rhi.vulkan.createSparseBuffer");
				if (device->caps.sparseTier < sparse_tier::eBuffers)
				{
					return fail_value<buffer_handle>(error, error_code::eUnsupportedFeature, "this device cannot bind sparse memory to a buffer");
				}

				const vk::BufferCreateInfo bufferInfo(vk::BufferCreateFlagBits::eSparseBinding | vk::BufferCreateFlagBits::eSparseResidency,
					desc.size,
					vk::BufferUsageFlags(map_buffer_usage(desc.usage)),
					vk::SharingMode::eExclusive);

				const auto created = device->device.createBuffer(bufferInfo, nullptr, device->dispatch);
				if (created.result != vk::Result::eSuccess)
				{
					return fail_allocation_value<buffer_handle>(error, "vkCreateBuffer failed for a sparse buffer", created.result);
				}

				auto raw = static_cast<VkBuffer>(created.value);
				name_vulkan_object(device, vk::ObjectType::eBuffer, std::bit_cast<std::uint64_t>(raw), desc.debugName);

				const buffer_handle handle = device->bufferSlots.store(buffer_slot{
					.buffer = raw,
					.size	= desc.size,
					.sparse = true,
					.desc	= detail_rhi::recorded(desc),
				});

				if (!handle.is_valid())
				{
					device->device.destroyBuffer(created.value, nullptr, device->dispatch);
					return fail_value<buffer_handle>(error, error_code::eOutOfHostMemory, "Vulkan buffer handle tracking failed");
				}

				return return_value(handle, error);
			}
		} // namespace

		buffer_handle vulkan_create_buffer(void * impl, const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createBuffer");
			auto * device = static_cast<vulkan_device *>(impl);
			if (!vulkan_refuse_unexportable(device,
					desc.exportableHandleTypes,
					external_object_kind::eBuffer,
					format::eUndefined,
					map_buffer_usage(desc.usage),
					"buffer creation asked for an external handle type this adapter cannot export",
					error))
			{
				return buffer_handle{};
			}

			if (desc.size == 0)
			{
				return fail_value<buffer_handle>(error, error_code::eInvalidArgument, "buffer size must be greater than zero");
			}

			if (!vulkan_refuse_ray_tracing_usage(desc.usage, device->caps.supportsRayTracing, error))
			{
				return buffer_handle{};
			}

			if (desc.allowSparseBinding)
			{
				return vulkan_create_sparse_buffer(device, desc, error);
			}

			vk::BufferCreateInfo bufferCreateInfo({}, desc.size, map_buffer_usage(desc.usage), vk::SharingMode::eExclusive);

			vk::ExternalMemoryBufferCreateInfo externalBufferInfo;
			vk::ExportMemoryAllocateInfo exportInfo;
			const bool exportable = !desc.exportableHandleTypes.empty();
			if (exportable)
			{
				externalBufferInfo.handleTypes = map_memory_handle_types(desc.exportableHandleTypes);
				exportInfo.handleTypes		   = externalBufferInfo.handleTypes;
				bufferCreateInfo.pNext		   = &externalBufferInfo;
			}

			const VkBufferCreateInfo bufferInfo = bufferCreateInfo;
			VmaAllocationCreateFlags allocFlags = 0;
			VmaAllocationCreateInfo allocInfo{};
			allocInfo.usage = map_buffer_memory_usage(desc.memory, allocFlags);
			allocInfo.flags = allocFlags;

			VkBuffer raw			 = VK_NULL_HANDLE;
			VmaAllocation allocation = nullptr;
			if (exportable)
			{
				if (const VkResult made = vmaCreateDedicatedBuffer(device->allocator, &bufferInfo, &allocInfo, &exportInfo, &raw, &allocation, nullptr);
					made != VK_SUCCESS)
				{
					return fail_allocation_value<buffer_handle>(
						error, "vmaCreateDedicatedBuffer failed for an exportable buffer", static_cast<vk::Result>(made));
				}
			}
			else if (const VkResult made = vmaCreateBuffer(device->allocator, &bufferInfo, &allocInfo, &raw, &allocation, nullptr); made != VK_SUCCESS)
			{
				return fail_allocation_value<buffer_handle>(error, "vmaCreateBuffer failed", static_cast<vk::Result>(made));
			}

			profile_vma_allocation(device->allocator, allocation, GpuBufferPool);

			name_vulkan_object(device, vk::ObjectType::eBuffer, std::bit_cast<std::uint64_t>(raw), desc.debugName);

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
					error, error_code::eNativeApiError, "a host visible buffer came back from VMA without the mapping it asked for");
			}

			const buffer_handle handle = device->bufferSlots.store(buffer_slot{
				.buffer				   = raw,
				.allocation			   = allocation,
				.size				   = desc.size,
				.coherent			   = (memFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0,
				.hostVisible		   = mappable,
				.mapped				   = allocated.pMappedData,
				.exportableHandleTypes = desc.exportableHandleTypes,
				.desc				   = detail_rhi::recorded(desc),
			});

			if (!handle.is_valid())
			{
				profile_vma_release(allocation, GpuBufferPool);
				vmaDestroyBuffer(device->allocator, raw, allocation);
				return fail_value<buffer_handle>(error, error_code::eOutOfHostMemory, "Vulkan buffer handle tracking failed");
			}

			return return_value(handle, error);
		}

		mapped_memory vulkan_map(void * impl, buffer_handle handle, const map_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.map");
			auto * device	   = static_cast<vulkan_device *>(impl);
			buffer_slot * slot = resolve_buffer(device, handle);
			if (slot == nullptr)
			{
				return fail_value<mapped_memory>(error, error_code::eInvalidHandle, "map of an invalid buffer handle");
			}

			if (!slot->hostVisible)
			{
				return fail_value<mapped_memory>(error, error_code::eInvalidArgument, "map of a buffer whose memory is not host visible");
			}

			std::uint64_t mapSize = desc.size;
			if (!bound_buffer_range(slot->size, desc.offset, mapSize))
			{
				return fail_value<mapped_memory>(error, error_code::eInvalidArgument, "map range is outside the buffer");
			}

			void * mapped = slot->mapped;
			if (slot->placedMemory != VK_NULL_HANDLE)
			{
				const heap_slot * heap = device->heapSlots.resolve(slot->placedHeap, true);
				if (heap == nullptr)
				{
					return fail_value<mapped_memory>(error, error_code::eInvalidState, "map of a placed buffer whose heap was destroyed");
				}

				mapped = std::span(static_cast<std::uint8_t *>(heap->mapped), heap->size).subspan(slot->placedOffset, slot->size).data();
			}

			if (!slot->mapCount.try_acquire())
			{
				return fail_value<mapped_memory>(error, error_code::eInvalidState, MapCountWouldOverflow);
			}

			return return_value(
				mapped_memory{
					.data	  = std::span(static_cast<std::uint8_t *>(mapped), slot->size).subspan(desc.offset, mapSize).data(),
					.size	  = mapSize,
					.coherent = slot->coherent,
				},
				error);
		}

		bool vulkan_unmap(void * impl, buffer_handle handle, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.unmap");
			auto * device	   = static_cast<vulkan_device *>(impl);
			buffer_slot * slot = resolve_buffer(device, handle);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "unmap of an invalid buffer handle");
			}

			if (!slot->mapCount.try_release())
			{
				return fail(error, error_code::eInvalidState, "unmap of a buffer with no map outstanding");
			}

			return succeed(error);
		}

		bool vulkan_flush_mapped_range(void * impl, buffer_handle handle, std::uint64_t offset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.flushMappedRange");
			auto * device	   = static_cast<vulkan_device *>(impl);
			buffer_slot * slot = resolve_buffer(device, handle);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "flush of an invalid buffer handle");
			}

			std::uint64_t bounded = size;
			if (!bound_buffer_range(slot->size, offset, bounded))
			{
				return fail(error, error_code::eInvalidArgument, "flush range is outside the buffer");
			}

			if (slot->placedMemory != VK_NULL_HANDLE)
			{
				return succeed(error);
			}

			if (const VkResult flushed = vmaFlushAllocation(device->allocator, slot->allocation, offset, bounded); flushed != VK_SUCCESS)
			{
				return fail_native(error, "vmaFlushAllocation failed", static_cast<vk::Result>(flushed));
			}

			return succeed(error);
		}

		bool vulkan_invalidate_mapped_range(void * impl, buffer_handle handle, std::uint64_t offset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.invalidateMappedRange");
			auto * device	   = static_cast<vulkan_device *>(impl);
			buffer_slot * slot = resolve_buffer(device, handle);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "invalidate of an invalid buffer handle");
			}

			std::uint64_t bounded = size;
			if (!bound_buffer_range(slot->size, offset, bounded))
			{
				return fail(error, error_code::eInvalidArgument, "invalidate range is outside the buffer");
			}

			if (slot->placedMemory != VK_NULL_HANDLE)
			{
				return succeed(error);
			}

			if (const VkResult invalidated = vmaInvalidateAllocation(device->allocator, slot->allocation, offset, bounded); invalidated != VK_SUCCESS)
			{
				return fail_native(error, "vmaInvalidateAllocation failed", static_cast<vk::Result>(invalidated));
			}

			return succeed(error);
		}

		namespace
		{
			[[nodiscard]] vk::ImageCreateFlags texture_create_flags(const texture_desc & desc) AZO_NOEXCEPT
			{
				vk::ImageCreateFlags flags{};
				if (desc.type == texture_type::eTexCube)
				{
					flags |= vk::ImageCreateFlagBits::eCubeCompatible;
				}

				if (desc.allowFormatViews || is_multi_planar_format(desc.format))
				{
					flags |= vk::ImageCreateFlagBits::eMutableFormat;
				}

				return flags;
			}
		} // namespace

		bool vulkan_image_create_info(const texture_desc & desc, vk::ImageCreateInfo & out, rhi::error * error) AZO_NOEXCEPT
		{
			if (desc.width == 0 || desc.height == 0 || desc.depth == 0)
			{
				return fail(error, error_code::eInvalidArgument, "texture extent must be non-zero in every dimension");
			}

			if (desc.mipLevels > detail_rhi::max_mip_levels(desc.width, desc.height, desc.type == texture_type::eTex3D ? desc.depth : 1))
			{
				return fail(error, error_code::eInvalidArgument, "texture asks for more mip levels than its extent can hold");
			}

			const vk::Format format = map_format(desc.format);
			if (format == vk::Format::eUndefined)
			{
				return fail(error, error_code::eUnsupportedFormat, "Vulkan texture: undefined or unsupported format");
			}

			out.flags		  = texture_create_flags(desc);
			out.imageType	  = map_image_type(desc.type);
			out.format		  = format;
			out.extent		  = vk::Extent3D{ desc.width, desc.height, desc.depth };
			out.mipLevels	  = desc.mipLevels;
			out.arrayLayers	  = desc.arrayLayers;
			out.samples		  = map_sample_count(desc.samples);
			out.tiling		  = vk::ImageTiling::eOptimal;
			out.usage		  = map_texture_usage(desc.usage);
			out.sharingMode	  = vk::SharingMode::eExclusive;
			out.initialLayout = vk::ImageLayout::eUndefined;

			return succeed(error);
		}

		texture_handle vulkan_finish_texture(
			vulkan_device * device, const texture_desc & desc, VkImage image, VmaAllocation allocation, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.finishTexture");
			name_vulkan_object(device, vk::ObjectType::eImage, std::bit_cast<std::uint64_t>(image), desc.debugName);

			const vk::Format format = map_format(desc.format);
			const texture_handle handle = device->textureSlots.store(texture_slot{
				.image				   = image,
				.allocation			   = allocation,
				.format				   = format,
				.samples			   = map_sample_count(desc.samples),
				.mipLevels			   = desc.mipLevels,
				.arrayLayers		   = desc.arrayLayers,
				.width				   = desc.width,
				.height				   = desc.height,
				.depth				   = desc.depth,
				.rhiFormat			   = desc.format,
				.usage				   = desc.usage,
				.mutableFormat		   = desc.allowFormatViews,
				.sparse				   = desc.allowSparseBinding,
				.exportableHandleTypes = desc.exportableHandleTypes,
				.desc				   = detail_rhi::recorded(desc),
			});

			if (!handle.is_valid())
			{
				profile_vma_release(allocation, GpuTexturePool);
				vmaDestroyImage(device->allocator, image, allocation);
				return fail_value<texture_handle>(error, error_code::eOutOfHostMemory, "Vulkan texture handle tracking failed");
			}

			return return_value(handle, error);
		}

		texture_handle vulkan_create_texture(void * impl, const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createTexture");
			auto * device = static_cast<vulkan_device *>(impl);
			if (!vulkan_refuse_unexportable(device,
					desc.exportableHandleTypes,
					external_object_kind::eTexture,
					desc.format,
					ExternalQueryBufferUsage,
					"texture creation asked for an external handle type this adapter cannot export for that format",
					error))
			{
				return texture_handle{};
			}

			vk::ImageCreateInfo imageInfo{};
			if (!vulkan_image_create_info(desc, imageInfo, error))
			{
				return texture_handle{};
			}

			VkImage image			 = VK_NULL_HANDLE;
			VmaAllocation allocation = nullptr;

			if (desc.allowSparseBinding)
			{
				if (desc.type == texture_type::eTex1D)
				{
					return fail_value<texture_handle>(
						error, error_code::eInvalidArgument, "Vulkan has no sparse residency for a 1D texture, so a 1D texture cannot be sparse");
				}

				if (desc.samples != sample_count::e1)
				{
					return fail_value<texture_handle>(error,
						error_code::eUnsupportedFeature,
						"this device enables no multisampled sparse residency, so a multisampled texture cannot be sparse");
				}

				const sparse_tier needed = desc.type == texture_type::eTex3D ? sparse_tier::eResidentVolumes : sparse_tier::eResidentTextures;
				if (device->caps.sparseTier < needed)
				{
					return fail_value<texture_handle>(
						error, error_code::eUnsupportedFeature, "this device cannot bind sparse memory to a texture of that shape");
				}

				imageInfo.flags |= vk::ImageCreateFlagBits::eSparseBinding | vk::ImageCreateFlagBits::eSparseResidency;
			}

			vk::ExternalMemoryImageCreateInfo externalImageInfo;
			vk::ExportMemoryAllocateInfo exportInfo;
			const bool exportable = !desc.exportableHandleTypes.empty();
			if (exportable)
			{
				externalImageInfo.handleTypes = map_memory_handle_types(desc.exportableHandleTypes);
				exportInfo.handleTypes		  = externalImageInfo.handleTypes;
				imageInfo.pNext				  = &externalImageInfo;
			}

			const VkImageCreateInfo cImageInfo	= imageInfo;
			VmaAllocationCreateFlags allocFlags = 0;
			VmaAllocationCreateInfo allocInfo{};
			allocInfo.usage = map_memory_usage(desc.memory, allocFlags);
			allocInfo.flags = allocFlags;

			if (desc.allowSparseBinding)
			{
				const auto created = device->device.createImage(imageInfo, nullptr, device->dispatch);
				if (created.result != vk::Result::eSuccess)
				{
					return fail_allocation_value<texture_handle>(error, "vkCreateImage failed for a sparse texture", created.result);
				}

				image = static_cast<VkImage>(created.value);
			}
			else if (exportable)
			{
				if (const VkResult made = vmaCreateDedicatedImage(device->allocator, &cImageInfo, &allocInfo, &exportInfo, &image, &allocation, nullptr);
					made != VK_SUCCESS)
				{
					return fail_allocation_value<texture_handle>(
						error, "vmaCreateDedicatedImage failed for an exportable texture", static_cast<vk::Result>(made));
				}
			}
			else if (const VkResult made = vmaCreateImage(device->allocator, &cImageInfo, &allocInfo, &image, &allocation, nullptr); made != VK_SUCCESS)
			{
				return fail_allocation_value<texture_handle>(error, "vmaCreateImage failed", static_cast<vk::Result>(made));
			}

			profile_vma_allocation(device->allocator, allocation, GpuTexturePool);

			return vulkan_finish_texture(device, desc, image, allocation, error);
		}

		[[nodiscard]] bool find_memory_type_for_heap(vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch, heap_type type,
			std::uint32_t & outIndex, bool & outHostVisible, bool & outCoherent) AZO_NOEXCEPT
		{
			const vk::PhysicalDeviceMemoryProperties props = phys.getMemoryProperties(dispatch);
			const bool wantHost							   = type == heap_type::eCpuUpload || type == heap_type::eCpuReadback;
			const vk::MemoryPropertyFlags required		   = wantHost ? (vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent)
																	  : vk::MemoryPropertyFlags{ vk::MemoryPropertyFlagBits::eDeviceLocal };
			for (std::uint32_t i = 0; i < props.memoryTypeCount; ++i)
			{
				const vk::MemoryPropertyFlags flags = azo::rhi::detail_rhi::at(props.memoryTypes, i).propertyFlags;
				if ((flags & required) == required)
				{
					outIndex	   = i;
					outHostVisible = static_cast<bool>(flags & vk::MemoryPropertyFlagBits::eHostVisible);
					outCoherent	   = static_cast<bool>(flags & vk::MemoryPropertyFlagBits::eHostCoherent);
					return true;
				}
			}

			return false;
		}

		[[nodiscard]] heap_slot * resolve_heap(vulkan_device * device, heap_handle handle) AZO_NOEXCEPT
		{
			return device->heapSlots.resolve(handle, HandleAlreadyChecked);
		}

		heap_handle vulkan_create_heap(void * impl, const heap_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createHeap");
			auto * device = static_cast<vulkan_device *>(impl);
			if (!vulkan_refuse_unexportable(device,
					desc.exportableHandleTypes,
					external_object_kind::eHeap,
					format::eUndefined,
					ExternalQueryBufferUsage,
					"heap creation asked for an external handle type this adapter cannot export",
					error))
			{
				return heap_handle{};
			}

			if (desc.size == 0)
			{
				return fail_value<heap_handle>(error, error_code::eInvalidArgument, "heap size must be greater than zero");
			}

			std::uint32_t typeIndex = 0;
			bool hostVisible		= false;
			bool coherent			= false;
			if (!find_memory_type_for_heap(device->phys, device->dispatch, desc.type, typeIndex, hostVisible, coherent))
			{
				return fail_value<heap_handle>(error, error_code::eUnsupportedFeature, "no memory type matches the requested heap");
			}

			vk::MemoryAllocateInfo allocateInfo(desc.size, typeIndex);
			vk::ExportMemoryAllocateInfo exportInfo;
			if (!desc.exportableHandleTypes.empty())
			{
				exportInfo.handleTypes = map_memory_handle_types(desc.exportableHandleTypes);
				allocateInfo.pNext	   = &exportInfo;
			}

			const auto allocated = device->device.allocateMemory(allocateInfo, nullptr, device->dispatch);
			if (allocated.result != vk::Result::eSuccess)
			{
				return fail_allocation_value<heap_handle>(error, "Vulkan heap allocation failed", allocated.result);
			}

			profile_device_memory(allocated.value, desc.size);

			// Placed buffers share a mapping because vkMapMemory requires the memory to be unmapped.
			// https://docs.vulkan.org/spec/latest/chapters/memory.html#VUID-vkMapMemory-memory-00678
			void * mapped = nullptr;
			if (hostVisible)
			{
				if (const vk::Result mapResult = device->device.mapMemory(allocated.value, 0, VK_WHOLE_SIZE, vk::MemoryMapFlags{}, &mapped, device->dispatch);
					mapResult != vk::Result::eSuccess)
				{
					profile_device_memory_release(allocated.value);
					device->device.freeMemory(allocated.value, nullptr, device->dispatch);
					return fail_native_value<heap_handle>(error, "vkMapMemory failed for a host visible heap", mapResult);
				}
			}

			const heap_handle handle = device->heapSlots.store(heap_slot{
				.memory				   = allocated.value,
				.size				   = desc.size,
				.memoryTypeIndex	   = typeIndex,
				.hostVisible		   = hostVisible,
				.coherent			   = coherent,
				.mapped				   = mapped,
				.exportableHandleTypes = desc.exportableHandleTypes,
			});

			if (!handle.is_valid())
			{
				profile_device_memory_release(allocated.value);
				device->device.freeMemory(allocated.value, nullptr, device->dispatch);
				return fail_value<heap_handle>(error, error_code::eOutOfHostMemory, "Vulkan heap handle tracking failed");
			}

			return return_value(handle, error);
		}

		buffer_handle vulkan_create_placed_buffer(void * impl, const placed_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createPlacedBuffer");
			auto * device = static_cast<vulkan_device *>(impl);

			if (desc.buffer.size == 0)
			{
				return fail_value<buffer_handle>(error, error_code::eInvalidArgument, "placed buffer size must be greater than zero");
			}

			if (!vulkan_refuse_ray_tracing_usage(desc.buffer.usage, device->caps.supportsRayTracing, error))
			{
				return buffer_handle{};
			}

			heap_slot heap{};
			{
				const heap_slot * slot = resolve_heap(device, desc.heap);
				if (slot == nullptr)
				{
					return fail_value<buffer_handle>(error, error_code::eInvalidHandle, "placed buffer with an invalid heap handle");
				}

				heap = *slot;
			}

			const auto created = device->device.createBuffer(
				vk::BufferCreateInfo({}, desc.buffer.size, map_buffer_usage(desc.buffer.usage), vk::SharingMode::eExclusive), nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native_value<buffer_handle>(error, "Vulkan placed buffer creation failed", created.result);
			}

			const vk::Buffer buffer			  = created.value;
			const vk::MemoryRequirements reqs = device->device.getBufferMemoryRequirements(buffer, device->dispatch);
			if (((reqs.memoryTypeBits & (1u << heap.memoryTypeIndex)) == 0) || (desc.offset % reqs.alignment) != 0 || desc.offset > heap.size ||
				reqs.size > heap.size - desc.offset)
			{
				device->device.destroyBuffer(buffer, nullptr, device->dispatch);
				return fail_value<buffer_handle>(
					error, error_code::eValidationFailed, "placed buffer does not fit the heap (memory type, alignment, or range)");
			}

			if (const vk::Result bound = device->device.bindBufferMemory(buffer, heap.memory, desc.offset, device->dispatch); bound != vk::Result::eSuccess)
			{
				device->device.destroyBuffer(buffer, nullptr, device->dispatch);
				return fail_native_value<buffer_handle>(error, "Vulkan placed buffer memory binding failed", bound);
			}

			const buffer_handle handle = device->bufferSlots.store(buffer_slot{
				.buffer		  = buffer,
				.allocation	  = nullptr,
				.size		  = desc.buffer.size,
				.coherent	  = heap.coherent,
				.hostVisible  = heap.hostVisible,
				.placedMemory = heap.memory,
				.placedOffset = desc.offset,
				.placedHeap	  = desc.heap,
				.desc		  = detail_rhi::recorded(desc.buffer),
			});

			if (!handle.is_valid())
			{
				device->device.destroyBuffer(buffer, nullptr, device->dispatch);
				return fail_value<buffer_handle>(error, error_code::eOutOfHostMemory, "Vulkan placed buffer handle tracking failed");
			}

			return return_value(handle, error);
		}

		texture_handle vulkan_create_placed_texture(void * impl, const placed_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createPlacedTexture");
			auto * device		   = static_cast<vulkan_device *>(impl);
			const texture_desc & t = desc.texture;
			if (t.width == 0 || t.height == 0 || t.depth == 0)
			{
				return fail_value<texture_handle>(error, error_code::eInvalidArgument, "texture extent must be non-zero in every dimension");
			}

			if (t.mipLevels > detail_rhi::max_mip_levels(t.width, t.height, t.type == texture_type::eTex3D ? t.depth : 1))
			{
				return fail_value<texture_handle>(error, error_code::eInvalidArgument, "texture asks for more mip levels than its extent can hold");
			}

			const vk::Format format = map_format(t.format);
			if (format == vk::Format::eUndefined)
			{
				return fail_value<texture_handle>(error, error_code::eUnsupportedFormat, "placed texture: undefined or unsupported format");
			}

			heap_slot heap{};
			{
				const heap_slot * slot = resolve_heap(device, desc.heap);
				if (slot == nullptr)
				{
					return fail_value<texture_handle>(error, error_code::eInvalidHandle, "placed texture with an invalid heap handle");
				}

				heap = *slot;
			}

			const std::uint32_t layers = t.arrayLayers;
			vk::ImageCreateInfo imageInfo{};
			imageInfo.flags			= texture_create_flags(t);
			imageInfo.imageType		= map_image_type(t.type);
			imageInfo.format		= format;
			imageInfo.extent		= vk::Extent3D{ t.width, t.height, t.depth };
			imageInfo.mipLevels		= t.mipLevels;
			imageInfo.arrayLayers	= layers;
			imageInfo.samples		= map_sample_count(t.samples);
			imageInfo.tiling		= vk::ImageTiling::eOptimal;
			imageInfo.usage			= map_texture_usage(t.usage);
			imageInfo.sharingMode	= vk::SharingMode::eExclusive;
			imageInfo.initialLayout = vk::ImageLayout::eUndefined;

			const auto createdImage = device->device.createImage(imageInfo, nullptr, device->dispatch);
			if (createdImage.result != vk::Result::eSuccess)
			{
				return fail_native_value<texture_handle>(error, "Vulkan placed texture creation failed", createdImage.result);
			}

			const vk::Image image			  = createdImage.value;
			const vk::MemoryRequirements reqs = device->device.getImageMemoryRequirements(image, device->dispatch);
			if (((reqs.memoryTypeBits & (1u << heap.memoryTypeIndex)) == 0) || (desc.offset % reqs.alignment) != 0 || desc.offset > heap.size ||
				reqs.size > heap.size - desc.offset)
			{
				device->device.destroyImage(image, nullptr, device->dispatch);
				return fail_value<texture_handle>(
					error, error_code::eValidationFailed, "placed texture does not fit the heap (memory type, alignment, or range)");
			}

			if (const vk::Result bound = device->device.bindImageMemory(image, heap.memory, desc.offset, device->dispatch); bound != vk::Result::eSuccess)
			{
				device->device.destroyImage(image, nullptr, device->dispatch);
				return fail_native_value<texture_handle>(error, "Vulkan placed texture memory binding failed", bound);
			}

			const texture_handle handle = device->textureSlots.store(texture_slot{
				.image		   = image,
				.allocation	   = nullptr,
				.format		   = format,
				.samples	   = map_sample_count(t.samples),
				.mipLevels	   = t.mipLevels,
				.arrayLayers   = layers,
				.width		   = t.width,
				.height		   = t.height,
				.depth		   = t.depth,
				.rhiFormat	   = t.format,
				.usage		   = t.usage,
				.mutableFormat = t.allowFormatViews,
				.desc		   = detail_rhi::recorded(t),
			});

			if (!handle.is_valid())
			{
				device->device.destroyImage(image, nullptr, device->dispatch);
				return fail_value<texture_handle>(error, error_code::eOutOfHostMemory, "Vulkan placed texture handle tracking failed");
			}

			return return_value(handle, error);
		}

		bool vulkan_get_texture_memory_info(void * impl, const texture_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.getTextureMemoryInfo");
			auto * device = static_cast<vulkan_device *>(impl);

			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "getTextureMemoryInfo output pointer is null");
			}

			if (desc.width == 0 || desc.height == 0 || desc.depth == 0)
			{
				return fail(error, error_code::eInvalidArgument, "texture extent must be non-zero in every dimension");
			}

			const vk::Format format = map_format(desc.format);
			if (format == vk::Format::eUndefined)
			{
				return fail(error, error_code::eUnsupportedFormat, "texture memory query: undefined or unsupported format");
			}

			const std::uint32_t layers = desc.arrayLayers;
			vk::ImageCreateInfo imageInfo{};
			imageInfo.flags			= texture_create_flags(desc);
			imageInfo.imageType		= map_image_type(desc.type);
			imageInfo.format		= format;
			imageInfo.extent		= vk::Extent3D{ desc.width, desc.height, desc.depth };
			imageInfo.mipLevels		= desc.mipLevels;
			imageInfo.arrayLayers	= layers;
			imageInfo.samples		= map_sample_count(desc.samples);
			imageInfo.tiling		= vk::ImageTiling::eOptimal;
			imageInfo.usage			= map_texture_usage(desc.usage);
			imageInfo.sharingMode	= vk::SharingMode::eExclusive;
			imageInfo.initialLayout = vk::ImageLayout::eUndefined;

			const auto created = device->device.createImage(imageInfo, nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native(error, "Vulkan texture memory query failed", created.result);
			}

			const vk::MemoryRequirements reqs = device->device.getImageMemoryRequirements(created.value, device->dispatch);
			device->device.destroyImage(created.value, nullptr, device->dispatch);
			out->size	   = reqs.size;
			out->alignment = reqs.alignment;

			return succeed(error);
		}

		bool vulkan_get_buffer_memory_info(void * impl, const buffer_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.getBufferMemoryInfo");
			auto * device = static_cast<vulkan_device *>(impl);

			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "getBufferMemoryInfo output pointer is null");
			}

			if (desc.size == 0)
			{
				return fail(error, error_code::eInvalidArgument, "buffer size must be greater than zero");
			}

			const auto created = device->device.createBuffer(
				vk::BufferCreateInfo({}, desc.size, map_buffer_usage(desc.usage), vk::SharingMode::eExclusive), nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native(error, "Vulkan buffer memory query failed", created.result);
			}

			const vk::MemoryRequirements reqs = device->device.getBufferMemoryRequirements(created.value, device->dispatch);
			device->device.destroyBuffer(created.value, nullptr, device->dispatch);
			out->size	   = reqs.size;
			out->alignment = reqs.alignment;

			return succeed(error);
		}

		texture_view_handle vulkan_create_texture_view(void * impl, texture_handle texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createTextureView");
			auto * device = static_cast<vulkan_device *>(impl);
			vk::Image image;
			vk::Format textureFormat		   = vk::Format::eUndefined;
			vk::SampleCountFlagBits texSamples = vk::SampleCountFlagBits::e1;
			std::uint32_t texMips			   = 1;
			std::uint32_t texLayers			   = 1;
			bool texMutableFormat			   = false;
			rhi::flags<texture_usage> texUsage;
			rhi::format texRhiFormat = format::eUndefined;
			{
				const texture_slot * const resolved = device->textureSlots.resolve(texture, HandleAlreadyChecked);
				if (resolved == nullptr)
				{
					return fail_value<texture_view_handle>(error, error_code::eInvalidHandle, "texture view of an invalid or stale texture handle");
				}

				const texture_slot & slot = *resolved;

				image			 = vk::Image(slot.image);
				textureFormat	 = slot.format;
				texSamples		 = slot.samples;
				texMips			 = slot.mipLevels;
				texLayers		 = slot.arrayLayers;
				texMutableFormat = slot.mutableFormat;
				texUsage		 = slot.usage;
				texRhiFormat	 = slot.rhiFormat;
			}

			if (!desc.swizzle.is_identity())
			{
				if (!device->caps.supportsTextureViewSwizzle)
				{
					return fail_value<texture_view_handle>(
						error, error_code::eUnsupportedFeature, "texture view swizzle is not supported by this Vulkan adapter");
				}

				if (usage_forbids_swizzle(resolve_view_usage(desc.usage, texUsage)))
				{
					return fail_value<texture_view_handle>(
						error, error_code::eInvalidArgument, "a swizzled texture view must be sampled only, so narrow texture_view_desc::usage to eSampled");
				}
			}

			if (const char * rule = detail_rhi::view_range_refusal(desc.type, desc.range, texMips, texLayers); rule != nullptr)
			{
				return fail_value<texture_view_handle>(error, error_code::eInvalidArgument, rule);
			}

			const std::uint32_t plane = plane_index_of(desc.range.aspects);

			vk::SamplerYcbcrConversionInfo conversionInfo{};
			if (desc.ycbcrConversion != nullptr)
			{
				if (!device->caps.supportsSamplerYcbcrConversion)
				{
					return fail_value<texture_view_handle>(error,
						error_code::eUnsupportedFeature,
						"texture view Y'CbCr conversion needs device_feature::eSamplerYcbcrConversion, which this device did not enable");
				}

				if (plane != NoPlane)
				{
					return fail_value<texture_view_handle>(
						error, error_code::eInvalidArgument, "a texture view naming a plane reads it raw and cannot also carry a Y'CbCr conversion");
				}

				vk::Result conversionResult = vk::Result::eSuccess;
				conversionInfo.conversion	= acquire_ycbcr_conversion(device, *desc.ycbcrConversion, conversionResult);
				if (!conversionInfo.conversion)
				{
					return fail_native_value<texture_view_handle>(error, "Vulkan texture view Y'CbCr conversion creation failed", conversionResult);
				}
			}
			else if (plane == NoPlane && is_multi_planar_format(texRhiFormat))
			{
				return fail_value<texture_view_handle>(error,
					error_code::eInvalidArgument,
					"a texture view of a multi-planar format must either name a plane aspect or carry a Y'CbCr conversion");
			}

			vk::Format viewFormat = vk::Format::eUndefined;
			if (plane != NoPlane)
			{
				const rhi::format planeFormat = plane_format_of(texRhiFormat, plane);
				if (planeFormat == format::eUndefined)
				{
					return fail_value<texture_view_handle>(
						error, error_code::eInvalidArgument, "texture view names a plane the source texture's format does not have");
				}

				viewFormat = desc.format == format::eUndefined ? map_format(planeFormat) : map_format(desc.format);
			}
			else
			{
				viewFormat = desc.format == format::eUndefined ? textureFormat : map_format(desc.format);

				if (viewFormat != textureFormat && !texMutableFormat)
				{
					return fail_value<texture_view_handle>(
						error, error_code::eInvalidArgument, "texture view names a format the source texture was not created with allowFormatViews for");
				}
			}

			vk::ImageSubresourceRange subresource	= map_subresource_range(desc.range);
			const vk::ImageAspectFlags formatAspect = aspect_for_view_format(viewFormat);
			if (subresource.aspectMask == vk::ImageAspectFlags{ vk::ImageAspectFlagBits::eColor } && formatAspect != vk::ImageAspectFlagBits::eColor)
			{
				subresource.aspectMask = formatAspect;
			}

			vk::ImageViewCreateInfo viewInfo{};
			viewInfo.image			  = image;
			viewInfo.viewType		  = map_image_view_type(desc.type);
			viewInfo.format			  = viewFormat;
			viewInfo.components		  = map_component_mapping(desc.swizzle);
			viewInfo.subresourceRange = subresource;
			if (desc.ycbcrConversion != nullptr)
			{
				viewInfo.pNext = &conversionInfo;
			}

			const auto created = device->device.createImageView(viewInfo, nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native_value<texture_view_handle>(error, "Vulkan texture view creation failed", created.result);
			}

			const texture_view_handle handle = device->textureViewSlots.store(texture_view_slot{
				.view	 = created.value,
				.format	 = viewFormat,
				.samples = texSamples,
			});

			if (!handle.is_valid())
			{
				device->device.destroyImageView(created.value, nullptr, device->dispatch);
				return fail_value<texture_view_handle>(error, error_code::eOutOfHostMemory, "Vulkan texture view handle tracking failed");
			}

			return return_value(handle, error);
		}

		namespace
		{
			[[nodiscard]] bool binding_maps_agree(
				vulkan_device * device, const pipeline_layout_handle layoutHandle, const std::span<const shader_binary> shaders, rhi::error * error) AZO_NOEXCEPT
			{
				if (std::ranges::none_of(shaders,
						[](const shader_binary & shader) AZO_NOEXCEPT
						{
							return shader.bindingMap != nullptr;
						}))
				{
					return true;
				}

				const pipeline_layout_slot * const layout = device->pipelineLayoutSlots.resolve(layoutHandle, HandleAlreadyChecked);
				if (layout == nullptr)
				{
					return fail(error, error_code::eInvalidHandle, "pipeline references an invalid pipeline layout");
				}

				azo::vector<descriptor_set_layout_desc> abiSets;
				if (!detail_rhi::try_reserve(abiSets, layout->sets.size()))
				{
					return fail(error, error_code::eOutOfHostMemory, "Vulkan shader binding map check storage allocation failed");
				}

				for (const descriptor_set_layout_handle setHandle : layout->sets)
				{
					const descriptor_set_layout_slot * const setLayout = device->descriptorSetLayoutSlots.resolve(setHandle, HandleAlreadyChecked);
					if (setLayout == nullptr)
					{
						return fail(error, error_code::eInvalidHandle, "a descriptor set layout this pipeline layout was built from has been destroyed");
					}

					abiSets.push_back(descriptor_set_layout_desc{ .bindings = setLayout->bindings });
				}

				const shader_abi_layout abiLayout{ .sets = abiSets };

				for (const shader_binary & shader : shaders)
				{
					if (shader.bindingMap == nullptr)
					{
						continue;
					}

					const shader_binding_disagreement bad = check_shader_binding_map(vulkan_api::Id, device->caps.bindingTier, abiLayout, *shader.bindingMap);
					if (!bad.found)
					{
						continue;
					}

					if (bad.wrongAbiVersion)
					{
						return fail(error,
							error_code::eUnsupportedFormat,
							"a shader binary was built against a revision of the binding ABI this build does not implement");
					}

					if (bad.unknownToLayout)
					{
						return fail(error, error_code::eInvalidArgument, "a shader binary claims a binding the pipeline layout does not declare");
					}

					return fail(
						error, error_code::eInvalidArgument, "a shader binary put a binding at a different set and binding than this pipeline layout uses");
				}

				return true;
			}
		} // namespace

		pipeline_layout_handle vulkan_create_pipeline_layout(void * impl, const pipeline_layout_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createPipelineLayout");
			auto * device = static_cast<vulkan_device *>(impl);
			azo::vector<vk::DescriptorSetLayout> setLayouts;
			azo::vector<vk::PushConstantRange> ranges;
			if (!detail_rhi::try_reserve(setLayouts, desc.sets.size()) || !detail_rhi::try_reserve(ranges, desc.pushConstants.size()))
			{
				return fail_value<pipeline_layout_handle>(error, error_code::eOutOfHostMemory, "Vulkan pipeline layout storage allocation failed");
			}

			for (const descriptor_set_layout_handle & handle : desc.sets)
			{
				const vk::DescriptorSetLayout setLayout = resolve_descriptor_set_layout(device, handle);
				if (!setLayout)
				{
					return fail_value<pipeline_layout_handle>(
						error, error_code::eInvalidHandle, "pipeline layout with an invalid descriptor set layout handle");
				}

				setLayouts.push_back(setLayout);
			}

			for (const push_constant_range & pc : desc.pushConstants)
			{
				ranges.emplace_back(map_shader_stages(pc.stages), pc.offset, pc.size);
			}

			const auto created = device->device.createPipelineLayout(vk::PipelineLayoutCreateInfo({}, setLayouts, ranges), nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native_value<pipeline_layout_handle>(error, "Vulkan pipeline layout creation failed", created.result);
			}

			pipeline_layout_slot slot{ .layout = created.value };
			slot.sets.assign(desc.sets.data(), desc.sets.data() + desc.sets.size());

			const pipeline_layout_handle handle = device->pipelineLayoutSlots.store(std::move(slot));
			if (!handle.is_valid())
			{
				device->device.destroyPipelineLayout(created.value, nullptr, device->dispatch);
				return fail_value<pipeline_layout_handle>(error, error_code::eOutOfHostMemory, "Vulkan pipeline layout handle tracking failed");
			}

			return return_value(handle, error);
		}

		[[nodiscard]] vk::RenderPass get_or_create_render_pass(vulkan_device * device,
			azo::flat_hash_map<render_pass_key, vk::RenderPass, render_pass_key_hash> & cache, const render_pass_key & key, vk::Result & outResult)
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.getOrCreateRenderPass");
			outResult = vk::Result::eSuccess;

			if (const auto it = cache.find(key); it != cache.end())
			{
				return it->second;
			}

			azo::vector<vk::AttachmentDescription> attachments;
			azo::vector<vk::AttachmentReference> colorRefs;
			if (!detail_rhi::try_reserve(attachments, static_cast<std::size_t>(key.colorCount) + (key.hasDepth ? 1U : 0U)) ||
				!detail_rhi::try_reserve(colorRefs, key.colorCount))
			{
				return {};
			}

			for (std::uint32_t i = 0; i < key.colorCount; ++i)
			{
				const render_pass_attachment_key & a = azo::rhi::detail_rhi::at(key.colors, i);
				attachments.emplace_back(vk::AttachmentDescriptionFlags{},
					a.format,
					a.samples,
					a.loadOp,
					a.storeOp,
					vk::AttachmentLoadOp::eDontCare,
					vk::AttachmentStoreOp::eDontCare,
					a.layout,
					a.layout);
				colorRefs.emplace_back(i, a.layout);
			}

			vk::AttachmentReference depthRef;
			if (key.hasDepth)
			{
				const bool stencil = key.depth.format == vk::Format::eD24UnormS8Uint || key.depth.format == vk::Format::eD32SfloatS8Uint;
				attachments.emplace_back(vk::AttachmentDescriptionFlags{},
					key.depth.format,
					key.depth.samples,
					key.depth.loadOp,
					key.depth.storeOp,
					stencil ? key.depth.loadOp : vk::AttachmentLoadOp::eDontCare,
					stencil ? key.depth.storeOp : vk::AttachmentStoreOp::eDontCare,
					key.depth.layout,
					key.depth.layout);
				depthRef = vk::AttachmentReference(key.colorCount, key.depth.layout);
			}

			vk::SubpassDescription subpass;
			subpass.pipelineBindPoint = vk::PipelineBindPoint::eGraphics;
			subpass.setColorAttachments(colorRefs);
			if (key.hasDepth)
			{
				subpass.setPDepthStencilAttachment(&depthRef);
			}

			vk::RenderPassCreateInfo info;
			info.setAttachments(attachments);
			info.setSubpasses(subpass);

			const auto created = device->device.createRenderPass(info, nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				outResult = created.result;
				return {};
			}

			if (!detail_rhi::try_insert_or_assign(cache, key, created.value))
			{
				device->device.destroyRenderPass(created.value, nullptr, device->dispatch);
				return {};
			}

			return created.value;
		}

		[[nodiscard]] render_pass_key make_pipeline_render_pass_key(const graphics_pipeline_desc & desc) AZO_NOEXCEPT
		{
			render_pass_key key;

			const std::uint32_t colorCount = std::min(desc.renderTarget.colorFormatCount, static_cast<std::uint32_t>(key.colors.size()));

			key.colorCount						  = colorCount;
			const vk::SampleCountFlagBits samples = map_sample_count(desc.renderTarget.samples);
			for (std::uint32_t i = 0; i < colorCount; ++i)
			{
				azo::rhi::detail_rhi::at(key.colors, i) = render_pass_attachment_key{
					.format	 = map_format(azo::rhi::detail_rhi::at(desc.renderTarget.colorFormats, i)),
					.samples = samples,
					.loadOp	 = vk::AttachmentLoadOp::eLoad,
					.storeOp = vk::AttachmentStoreOp::eStore,
					.layout	 = vk::ImageLayout::eColorAttachmentOptimal,
				};
			}

			if (desc.renderTarget.depthStencilFormat != format::eUndefined)
			{
				key.hasDepth = true;
				key.depth	 = render_pass_attachment_key{
					.format	 = map_format(desc.renderTarget.depthStencilFormat),
					.samples = samples,
					.loadOp	 = vk::AttachmentLoadOp::eLoad,
					.storeOp = vk::AttachmentStoreOp::eStore,
					.layout	 = vk::ImageLayout::eDepthStencilAttachmentOptimal,
				};
			}

			return key;
		}

		[[nodiscard]] vk::PipelineCache resolve_pipeline_cache(vulkan_device * device, pipeline_cache_handle handle) AZO_NOEXCEPT
		{
			if (!handle.is_valid())
			{
				return vk::PipelineCache{};
			}

			const pipeline_cache_slot * slot = device->pipelineCacheSlots.resolve(handle, HandleAlreadyChecked);

			return slot != nullptr ? slot->cache : vk::PipelineCache{};
		}

		namespace
		{
			[[nodiscard]] bool shader_bytes_usable(const shader_binary & shader, rhi::error * error) AZO_NOEXCEPT
			{
				if (shader.format != shader_binary_format::eSpirV)
				{
					return fail(error, error_code::eUnsupportedFormat, "the Vulkan backend takes SPIR-V shader binaries");
				}

				if (shader.isSource)
				{
					return fail(error, error_code::eUnsupportedFormat, "the Vulkan backend has no shader compiler, so it takes compiled SPIR-V only");
				}

				if (shader.data == nullptr || shader.size == 0)
				{
					return fail(error, error_code::eInvalidArgument, "shader binary has no bytes");
				}

				if (shader.size % sizeof(std::uint32_t) != 0)
				{
					return fail(error, error_code::eUnsupportedFormat, "a SPIR-V binary is a whole number of 32-bit words");
				}

				return true;
			}
		} // namespace

		graphics_pipeline_handle vulkan_create_graphics_pipeline(void * impl, const graphics_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createGraphicsPipeline");
			auto * device = static_cast<vulkan_device *>(impl);

			if (desc.vertexInput == nullptr)
			{
				return fail_value<graphics_pipeline_handle>(error,
					error_code::eUnsupportedFeature,
					"graphics pipeline without vertex input needs a mesh or task stage, which this backend does not have");
			}

			const vertex_input_desc & vertexInput = *desc.vertexInput;

			if (desc.raster.conservativeRasterEnable && device->caps.conservativeRasterTier == conservative_raster_tier::eNone)
			{
				return fail_value<graphics_pipeline_handle>(
					error, error_code::eUnsupportedFeature, "conservative rasterization was requested on a device that reports none");
			}

			if (vertexInput.topology == primitive_topology::ePatchList && vertexInput.patchControlPoints == 0)
			{
				return fail_value<graphics_pipeline_handle>(error, error_code::eInvalidArgument, "a patch list needs a non-zero patchControlPoints");
			}

			if (desc.renderTarget.colorFormatCount > desc.renderTarget.colorFormats.size() || desc.blend.attachmentCount > desc.blend.attachments.size())
			{
				return fail_value<graphics_pipeline_handle>(
					error, error_code::eInvalidArgument, "graphics pipeline names more color attachments than a render target can hold");
			}

			if (desc.shaders.empty())
			{
				return fail_value<graphics_pipeline_handle>(error, error_code::eInvalidArgument, "graphics pipeline requires at least one shader stage");
			}

			azo::vector<vk::ShaderModule> modules;

			auto moduleGuard = make_scope_exit(
				[&] AZO_NOEXCEPT
				{
					for (const vk::ShaderModule module : modules)
					{
						if (module)
						{
							device->device.destroyShaderModule(module, nullptr, device->dispatch);
						}
					}
				});

			const vk::PipelineLayout layout = resolve_pipeline_layout(device, desc.layout);
			if (!layout)
			{
				return fail_value<graphics_pipeline_handle>(error, error_code::eInvalidHandle, "graphics pipeline references an invalid pipeline layout");
			}

			if (!binding_maps_agree(device, desc.layout, desc.shaders, error))
			{
				return {};
			}

			azo::vector<vk::PipelineShaderStageCreateInfo> stages;
			azo::vector<vk::VertexInputBindingDescription> bindings;
			azo::vector<vk::VertexInputAttributeDescription> attrs;
			if (!detail_rhi::try_reserve(stages, desc.shaders.size()) || !detail_rhi::try_reserve(modules, desc.shaders.size()) ||
				!detail_rhi::try_reserve(bindings, vertexInput.bindings.size()) || !detail_rhi::try_reserve(attrs, vertexInput.attributes.size()))
			{
				return fail_value<graphics_pipeline_handle>(error, error_code::eOutOfHostMemory, "Vulkan graphics pipeline storage allocation failed");
			}

			for (const shader_binary & shader : desc.shaders)
			{
				if (!shader_bytes_usable(shader, error))
				{
					return {};
				}

				const auto created = device->device.createShaderModule(
					vk::ShaderModuleCreateInfo({}, shader.size, static_cast<const std::uint32_t *>(shader.data)), nullptr, device->dispatch);
				if (created.result != vk::Result::eSuccess)
				{
					return fail_native_value<graphics_pipeline_handle>(error, "Vulkan shader module creation failed", created.result);
				}

				modules.push_back(created.value);
				stages.push_back(vk::PipelineShaderStageCreateInfo({}, map_shader_stage_bit(shader.stage), created.value, shader.entryPoint));
			}

			for (const vertex_binding_desc & b : vertexInput.bindings)
			{
				bindings.emplace_back(b.binding, b.stride, b.perInstance ? vk::VertexInputRate::eInstance : vk::VertexInputRate::eVertex);
			}

			for (const vertex_attribute_desc & a : vertexInput.attributes)
			{
				attrs.emplace_back(a.location, a.binding, map_format(a.format), a.offset);
			}

			const vk::PipelineVertexInputStateCreateInfo vertexInputState({}, bindings, attrs);

			const vk::PipelineInputAssemblyStateCreateInfo inputAssembly(
				{}, map_topology(vertexInput.topology), vertexInput.primitiveRestartEnable ? VK_TRUE : VK_FALSE);

			const vk::PipelineTessellationStateCreateInfo tessellation({}, vertexInput.patchControlPoints);
			const bool patches = vertexInput.topology == primitive_topology::ePatchList;
			constexpr vk::PipelineViewportStateCreateInfo viewportState({}, 1, nullptr, 1, nullptr);

			vk::PipelineRasterizationStateCreateInfo raster;
			raster.depthClampEnable		   = desc.raster.depthClampEnable ? VK_TRUE : VK_FALSE;
			raster.rasterizerDiscardEnable = desc.raster.rasterizerDiscardEnable ? VK_TRUE : VK_FALSE;
			raster.polygonMode			   = map_fill_mode(desc.raster.fillMode);
			raster.cullMode				   = map_cull_mode(desc.raster.cullMode);
			raster.frontFace			   = map_front_face(desc.raster.frontFace);
			raster.depthBiasEnable		   = desc.raster.depthBiasEnable ? VK_TRUE : VK_FALSE;
			raster.depthBiasConstantFactor = desc.raster.depthBiasConstantFactor;
			raster.depthBiasClamp		   = desc.raster.depthBiasClamp;
			raster.depthBiasSlopeFactor	   = desc.raster.depthBiasSlopeFactor;
			raster.lineWidth			   = 1.0f;

			const vk::PipelineRasterizationConservativeStateCreateInfoEXT conservative({}, vk::ConservativeRasterizationModeEXT::eOverestimate, 0.0f);
			if (desc.raster.conservativeRasterEnable)
			{
				raster.pNext = &conservative;
			}

			vk::PipelineMultisampleStateCreateInfo multisample;
			multisample.rasterizationSamples  = map_sample_count(desc.renderTarget.samples);
			multisample.alphaToCoverageEnable = desc.renderTarget.alphaToCoverageEnable ? VK_TRUE : VK_FALSE;
			const vk::SampleMask sampleMask	  = desc.renderTarget.sampleMask;

			if (desc.renderTarget.sampleMask != 0xffffffffu)
			{
				multisample.pSampleMask = &sampleMask;
			}

			vk::PipelineDepthStencilStateCreateInfo depthStencil;
			depthStencil.depthTestEnable	   = desc.depthStencil.depthTestEnable ? VK_TRUE : VK_FALSE;
			depthStencil.depthWriteEnable	   = desc.depthStencil.depthWriteEnable ? VK_TRUE : VK_FALSE;
			depthStencil.depthCompareOp		   = map_compare_op(desc.depthStencil.depthCompareOp);
			depthStencil.depthBoundsTestEnable = desc.depthStencil.depthBoundsTestEnable ? VK_TRUE : VK_FALSE;
			depthStencil.stencilTestEnable	   = desc.depthStencil.stencilTestEnable ? VK_TRUE : VK_FALSE;
			depthStencil.front				   = map_stencil_face(desc.depthStencil.front);
			depthStencil.back				   = map_stencil_face(desc.depthStencil.back);
			depthStencil.minDepthBounds		   = desc.depthStencil.minDepthBounds;
			depthStencil.maxDepthBounds		   = desc.depthStencil.maxDepthBounds;

			azo::vector<vk::PipelineColorBlendAttachmentState> blendAttachments;
			if (!detail_rhi::try_reserve(blendAttachments, desc.renderTarget.colorFormatCount))
			{
				return fail_value<graphics_pipeline_handle>(error, error_code::eOutOfHostMemory, "Vulkan graphics pipeline storage allocation failed");
			}

			for (std::uint32_t i = 0; i < desc.renderTarget.colorFormatCount; ++i)
			{
				const color_blend_attachment_desc a = detail_rhi::blend_attachment_for(desc.blend, i);
				vk::PipelineColorBlendAttachmentState state;
				state.blendEnable		  = a.blendEnable ? VK_TRUE : VK_FALSE;
				state.srcColorBlendFactor = map_blend_factor(a.srcColorBlendFactor);
				state.dstColorBlendFactor = map_blend_factor(a.dstColorBlendFactor);
				state.colorBlendOp		  = map_blend_op(a.colorBlendOp);
				state.srcAlphaBlendFactor = map_blend_factor(a.srcAlphaBlendFactor);
				state.dstAlphaBlendFactor = map_blend_factor(a.dstAlphaBlendFactor);
				state.alphaBlendOp		  = map_blend_op(a.alphaBlendOp);
				state.colorWriteMask	  = map_color_write_mask(a.colorWriteMask);
				blendAttachments.push_back(state);
			}

			vk::PipelineColorBlendStateCreateInfo colorBlend({}, desc.blend.logicOpEnable ? VK_TRUE : VK_FALSE, vk::LogicOp::eCopy, blendAttachments);
			colorBlend.setBlendConstants(std::to_array<float>(
				{ desc.blend.blendConstants[0], desc.blend.blendConstants[1], desc.blend.blendConstants[2], desc.blend.blendConstants[3] }));

			const azo::vector<vk::DynamicState> dynamics = map_dynamic_states(desc.dynamicStates);
			const vk::PipelineDynamicStateCreateInfo dynamicState({}, dynamics);

			vk::GraphicsPipelineCreateInfo pipelineInfo({},
				stages,
				&vertexInputState,
				&inputAssembly,
				patches ? &tessellation : nullptr,
				&viewportState,
				&raster,
				&multisample,
				&depthStencil,
				&colorBlend,
				&dynamicState,
				layout);

			azo::vector<vk::Format> colorFormats;
			vk::PipelineRenderingCreateInfo renderingInfo;
			if (device->dynamicRendering)
			{
				if (!detail_rhi::try_reserve(colorFormats, desc.renderTarget.colorFormatCount))
				{
					return fail_value<graphics_pipeline_handle>(error, error_code::eOutOfHostMemory, "Vulkan graphics pipeline storage allocation failed");
				}

				for (std::uint32_t i = 0; i < desc.renderTarget.colorFormatCount; ++i)
				{
					colorFormats.push_back(map_format(azo::rhi::detail_rhi::at(desc.renderTarget.colorFormats, i)));
				}

				const vk::Format depthFormat = map_format(desc.renderTarget.depthStencilFormat);
				renderingInfo.setColorAttachmentFormats(colorFormats);
				renderingInfo.depthAttachmentFormat	  = depthFormat;
				renderingInfo.stencilAttachmentFormat = has_stencil_aspect(desc.renderTarget.depthStencilFormat) ? depthFormat : vk::Format::eUndefined;
				pipelineInfo.pNext					  = &renderingInfo;
			}
			else
			{
				vk::Result renderPassResult = vk::Result::eSuccess;
				const vk::RenderPass renderPass =
					get_or_create_render_pass(device, device->renderPasses, make_pipeline_render_pass_key(desc), renderPassResult);
				if (!renderPass)
				{
					return fail_native_value<graphics_pipeline_handle>(error, "Vulkan render pass creation failed", renderPassResult);
				}

				pipelineInfo.renderPass = renderPass;
				pipelineInfo.subpass	= 0;
			}

			const vk::PipelineCache pipelineCache = resolve_pipeline_cache(device, desc.pipelineCache);
			const auto created					  = device->device.createGraphicsPipeline(pipelineCache, pipelineInfo, nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native_value<graphics_pipeline_handle>(error, "Vulkan graphics pipeline creation failed", created.result);
			}

			auto pipelineGuard = make_scope_exit(
				[&] AZO_NOEXCEPT
				{
					device->device.destroyPipeline(created.value, nullptr, device->dispatch);
				});

			const graphics_pipeline_handle storedHandle = device->graphicsPipelineSlots.store(graphics_pipeline_slot{ .pipeline = created.value });
			if (!storedHandle.is_valid())
			{
				return fail_value<graphics_pipeline_handle>(error, error_code::eOutOfHostMemory, "Vulkan graphics pipeline handle tracking failed");
			}

			pipelineGuard.release();

			return return_value(storedHandle, error);
		}

		timeline_handle vulkan_create_timeline(void * impl, const timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createTimeline");
			auto * device = static_cast<vulkan_device *>(impl);
			if (!vulkan_refuse_unexportable(device,
					desc.exportableHandleTypes,
					external_object_kind::eTimeline,
					format::eUndefined,
					ExternalQueryBufferUsage,
					"timeline creation asked for an external handle type this adapter cannot export",
					error))
			{
				return timeline_handle{};
			}

			vk::SemaphoreTypeCreateInfo typeInfo(vk::SemaphoreType::eTimeline, desc.initialValue);
			vk::ExportSemaphoreCreateInfo exportInfo;
			if (!desc.exportableHandleTypes.empty())
			{
				exportInfo.handleTypes = map_semaphore_handle_types(desc.exportableHandleTypes);
				typeInfo.pNext		   = &exportInfo;
			}

			const vk::SemaphoreCreateInfo info({}, &typeInfo);
			const auto created = device->device.createSemaphore(info, nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native_value<timeline_handle>(error, "Vulkan timeline creation failed", created.result);
			}

			const timeline_handle handle = device->timelineSlots.store(timeline_slot{
				.semaphore			   = created.value,
				.exportableHandleTypes = desc.exportableHandleTypes,
			});

			if (!handle.is_valid())
			{
				device->device.destroySemaphore(created.value, nullptr, device->dispatch);
				return fail_value<timeline_handle>(error, error_code::eOutOfHostMemory, "Vulkan timeline handle tracking failed");
			}

			return return_value(handle, error);
		}

		[[nodiscard]] vk::QueryType map_query_type(query_type type) AZO_NOEXCEPT
		{
			switch (type)
			{
			case query_type::eOcclusion:		  return vk::QueryType::eOcclusion;
			case query_type::ePipelineStatistics: return vk::QueryType::ePipelineStatistics;
			case query_type::eTimestamp:		  break;
			}

			return vk::QueryType::eTimestamp;
		}

		[[nodiscard]] vk::QueryPipelineStatisticFlags map_pipeline_statistics(rhi::flags<pipeline_statistic> stats) AZO_NOEXCEPT
		{
			vk::QueryPipelineStatisticFlags out{};
			if (stats.contains(pipeline_statistic::eInputAssemblyVertices))
			{
				out |= vk::QueryPipelineStatisticFlagBits::eInputAssemblyVertices;
			}

			if (stats.contains(pipeline_statistic::eInputAssemblyPrimitives))
			{
				out |= vk::QueryPipelineStatisticFlagBits::eInputAssemblyPrimitives;
			}

			if (stats.contains(pipeline_statistic::eVertexShaderInvocations))
			{
				out |= vk::QueryPipelineStatisticFlagBits::eVertexShaderInvocations;
			}

			if (stats.contains(pipeline_statistic::eClippingInvocations))
			{
				out |= vk::QueryPipelineStatisticFlagBits::eClippingInvocations;
			}

			if (stats.contains(pipeline_statistic::eClippingPrimitives))
			{
				out |= vk::QueryPipelineStatisticFlagBits::eClippingPrimitives;
			}

			if (stats.contains(pipeline_statistic::eFragmentShaderInvocations))
			{
				out |= vk::QueryPipelineStatisticFlagBits::eFragmentShaderInvocations;
			}

			if (stats.contains(pipeline_statistic::eComputeShaderInvocations))
			{
				out |= vk::QueryPipelineStatisticFlagBits::eComputeShaderInvocations;
			}

			return out;
		}

		query_pool_handle vulkan_create_query_pool(void * impl, const query_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createQueryPool");
			auto * device = static_cast<vulkan_device *>(impl);

			if (desc.queryCount == 0)
			{
				return fail_value<query_pool_handle>(error, error_code::eInvalidArgument, "query pool creation asked for no queries");
			}

			vk::QueryPoolCreateInfo info({}, map_query_type(desc.type), desc.queryCount);
			if (desc.type == query_type::ePipelineStatistics)
			{
				info.pipelineStatistics = map_pipeline_statistics(desc.statistics);
			}

			const auto created = device->device.createQueryPool(info, nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native_value<query_pool_handle>(error, "Vulkan query pool creation failed", created.result);
			}

			const query_pool_handle handle = device->queryPoolSlots.store(query_pool_slot{
				.pool		= created.value,
				.queryCount = desc.queryCount,
			});

			if (!handle.is_valid())
			{
				device->device.destroyQueryPool(created.value, nullptr, device->dispatch);
				return fail_value<query_pool_handle>(error, error_code::eOutOfHostMemory, "Vulkan query pool handle tracking failed");
			}

			return return_value(handle, error);
		}

		[[nodiscard]] query_pool_slot * resolve_query_pool(vulkan_device * device, query_pool_handle handle) AZO_NOEXCEPT
		{
			return device->queryPoolSlots.resolve(handle, HandleAlreadyChecked);
		}

		[[nodiscard]] vk::Filter map_filter(filter filter) AZO_NOEXCEPT
		{
			return filter == filter::eNearest ? vk::Filter::eNearest : vk::Filter::eLinear;
		}

		[[nodiscard]] vk::SamplerMipmapMode map_mipmap_mode(mipmap_mode mode) AZO_NOEXCEPT
		{
			return mode == mipmap_mode::eNearest ? vk::SamplerMipmapMode::eNearest : vk::SamplerMipmapMode::eLinear;
		}

		[[nodiscard]] vk::SamplerAddressMode map_address_mode(address_mode mode) AZO_NOEXCEPT
		{
			switch (mode)
			{
			case address_mode::eMirroredRepeat:	   return vk::SamplerAddressMode::eMirroredRepeat;
			case address_mode::eClampToEdge:	   return vk::SamplerAddressMode::eClampToEdge;
			case address_mode::eClampToBorder:	   return vk::SamplerAddressMode::eClampToBorder;
			case address_mode::eMirrorClampToEdge: return vk::SamplerAddressMode::eMirrorClampToEdge;
			case address_mode::eRepeat:			   break;
			}

			return vk::SamplerAddressMode::eRepeat;
		}

		[[nodiscard]] vk::BorderColor map_border_color(border_color color) AZO_NOEXCEPT
		{
			switch (color)
			{
			case border_color::eTransparentBlackInt:   return vk::BorderColor::eIntTransparentBlack;
			case border_color::eOpaqueBlackFloat:	   return vk::BorderColor::eFloatOpaqueBlack;
			case border_color::eOpaqueBlackInt:		   return vk::BorderColor::eIntOpaqueBlack;
			case border_color::eOpaqueWhiteFloat:	   return vk::BorderColor::eFloatOpaqueWhite;
			case border_color::eOpaqueWhiteInt:		   return vk::BorderColor::eIntOpaqueWhite;
			case border_color::eTransparentBlackFloat: break;
			}

			return vk::BorderColor::eFloatTransparentBlack;
		}

		sampler_handle vulkan_create_sampler(void * impl, const sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createSampler");
			auto * device = static_cast<vulkan_device *>(impl);

			if (const rhi::result<void> checked = detail_rhi::check_sampler_desc(desc, device->caps); !checked)
			{
				return fail_value<sampler_handle>(error, checked.get_error().code, checked.get_error().message);
			}

			vk::SamplerYcbcrConversionInfo conversionInfo{};
			if (desc.ycbcrConversion != nullptr)
			{
				if (!device->caps.supportsSamplerYcbcrConversion)
				{
					return fail_value<sampler_handle>(error,
						error_code::eUnsupportedFeature,
						"sampler Y'CbCr conversion needs device_feature::eSamplerYcbcrConversion, which this device did not enable");
				}

				const bool clampsToEdge =
					desc.addressU == address_mode::eClampToEdge && desc.addressV == address_mode::eClampToEdge && desc.addressW == address_mode::eClampToEdge;
				if (!clampsToEdge || desc.anisotropyEnable || desc.compareEnable)
				{
					return fail_value<sampler_handle>(error,
						error_code::eInvalidArgument,
						"a sampler with a Y'CbCr conversion must clamp to edge on every axis and enable neither anisotropy nor depth comparison");
				}

				vk::Result conversionResult = vk::Result::eSuccess;
				conversionInfo.conversion	= acquire_ycbcr_conversion(device, *desc.ycbcrConversion, conversionResult);
				if (!conversionInfo.conversion)
				{
					return fail_native_value<sampler_handle>(error, "Vulkan sampler Y'CbCr conversion creation failed", conversionResult);
				}
			}

			vk::SamplerCreateInfo info({},
				map_filter(desc.magFilter),
				map_filter(desc.minFilter),
				map_mipmap_mode(desc.mipmapMode),
				map_address_mode(desc.addressU),
				map_address_mode(desc.addressV),
				map_address_mode(desc.addressW),
				desc.mipLodBias,
				static_cast<vk::Bool32>(desc.anisotropyEnable),
				desc.maxAnisotropy,
				static_cast<vk::Bool32>(desc.compareEnable),
				map_compare_op(desc.compareOp),
				desc.minLod,
				desc.maxLod,
				map_border_color(desc.borderColor),
				VK_FALSE);
			if (desc.ycbcrConversion != nullptr)
			{
				info.pNext = &conversionInfo;
			}

			const auto created = device->device.createSampler(info, nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native_value<sampler_handle>(error, "Vulkan sampler creation failed", created.result);
			}

			const sampler_handle handle = device->samplerSlots.store(sampler_slot{ .sampler = created.value });
			if (!handle.is_valid())
			{
				device->device.destroySampler(created.value, nullptr, device->dispatch);
				return fail_value<sampler_handle>(error, error_code::eOutOfHostMemory, "Vulkan sampler handle tracking failed");
			}

			return return_value(handle, error);
		}

		compute_pipeline_handle vulkan_create_compute_pipeline(void * impl, const compute_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createComputePipeline");

			if (!desc.shader.threadgroupSize.is_stated())
			{
				return fail_value<compute_pipeline_handle>(error,
					error_code::eInvalidArgument,
					"compute pipeline needs a non-zero threadgroupSize on its shader, which no backend can recover from the binary");
			}

			auto * device					= static_cast<vulkan_device *>(impl);
			const vk::PipelineLayout layout = resolve_pipeline_layout(device, desc.layout);
			if (!layout)
			{
				return fail_value<compute_pipeline_handle>(error, error_code::eInvalidHandle, "compute pipeline with an invalid layout handle");
			}

			const azo::array stages{ desc.shader };
			if (!binding_maps_agree(device, desc.layout, stages, error))
			{
				return {};
			}

			if (!shader_bytes_usable(desc.shader, error))
			{
				return {};
			}

			const auto createdModule = device->device.createShaderModule(
				vk::ShaderModuleCreateInfo({}, desc.shader.size, static_cast<const std::uint32_t *>(desc.shader.data)), nullptr, device->dispatch);
			if (createdModule.result != vk::Result::eSuccess)
			{
				return fail_native_value<compute_pipeline_handle>(error, "Vulkan shader module creation failed", createdModule.result);
			}

			const auto moduleGuard = make_scope_exit(
				[&] AZO_NOEXCEPT
				{
					device->device.destroyShaderModule(createdModule.value, nullptr, device->dispatch);
				});

			const vk::PipelineShaderStageCreateInfo stage({}, vk::ShaderStageFlagBits::eCompute, createdModule.value, desc.shader.entryPoint);
			const vk::ComputePipelineCreateInfo info({}, stage, layout);
			const vk::PipelineCache pipelineCache = resolve_pipeline_cache(device, desc.pipelineCache);
			const auto created					  = device->device.createComputePipeline(pipelineCache, info, nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native_value<compute_pipeline_handle>(error, "Vulkan compute pipeline creation failed", created.result);
			}

			auto pipelineGuard = make_scope_exit(
				[&] AZO_NOEXCEPT
				{
					device->device.destroyPipeline(created.value, nullptr, device->dispatch);
				});

			const compute_pipeline_handle storedHandle = device->computePipelineSlots.store(compute_pipeline_slot{ .pipeline = created.value });
			if (!storedHandle.is_valid())
			{
				return fail_value<compute_pipeline_handle>(error, error_code::eOutOfHostMemory, "Vulkan compute pipeline handle tracking failed");
			}

			pipelineGuard.release();

			return return_value(storedHandle, error);
		}

		[[nodiscard]] vk::Pipeline resolve_compute_pipeline(const vulkan_device * device, compute_pipeline_handle handle) AZO_NOEXCEPT
		{
			const compute_pipeline_slot * slot = device->computePipelineSlots.resolve(handle, HandleAlreadyChecked);

			return slot != nullptr ? slot->pipeline : vk::Pipeline{};
		}

		pipeline_cache_handle vulkan_create_pipeline_cache(void * impl, const pipeline_cache_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createPipelineCache");
			auto * device = static_cast<vulkan_device *>(impl);
			const vk::PipelineCacheCreateInfo info({}, desc.initialSize, desc.initialData);
			const auto created = device->device.createPipelineCache(info, nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native_value<pipeline_cache_handle>(error, "Vulkan pipeline cache creation failed", created.result);
			}

			const pipeline_cache_handle handle = device->pipelineCacheSlots.store(pipeline_cache_slot{ .cache = created.value });
			if (!handle.is_valid())
			{
				device->device.destroyPipelineCache(created.value, nullptr, device->dispatch);
				return fail_value<pipeline_cache_handle>(error, error_code::eOutOfHostMemory, "Vulkan pipeline cache handle tracking failed");
			}

			return return_value(handle, error);
		}

		bool vulkan_get_pipeline_cache_data(void * impl, pipeline_cache_handle cache, pipeline_cache_data * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.getPipelineCacheData");
			auto * device			   = static_cast<vulkan_device *>(impl);
			pipeline_cache_slot * slot = device->pipelineCacheSlots.resolve(cache, true);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "getPipelineCacheData with an invalid or stale cache handle");
			}

			auto data = enumerate<std::uint8_t, std::size_t>(
				[&](std::size_t * count, std::uint8_t * values)
				{
					return device->device.getPipelineCacheData(slot->cache, count, values, device->dispatch);
				});
			if (data.result != vk::Result::eSuccess)
			{
				return fail_native(error, "Vulkan getPipelineCacheData failed", data.result);
			}

			slot->data = std::move(data.value);
			if (out != nullptr)
			{
				out->data = slot->data.data();
				out->size = slot->data.size();
			}

			return succeed(error);
		}

		binary_semaphore_handle vulkan_create_binary_semaphore(void * impl, const binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.createBinarySemaphore");
			auto * device = static_cast<vulkan_device *>(impl);
			if (!vulkan_refuse_unexportable(device,
					desc.exportableHandleTypes,
					external_object_kind::eBinarySemaphore,
					format::eUndefined,
					ExternalQueryBufferUsage,
					"binary semaphore creation asked for an external handle type this adapter cannot export",
					error))
			{
				return binary_semaphore_handle{};
			}

			vk::SemaphoreCreateInfo info{};
			vk::ExportSemaphoreCreateInfo exportInfo;
			if (!desc.exportableHandleTypes.empty())
			{
				exportInfo.handleTypes = map_semaphore_handle_types(desc.exportableHandleTypes);
				info.pNext			   = &exportInfo;
			}

			const auto created = device->device.createSemaphore(info, nullptr, device->dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return fail_native_value<binary_semaphore_handle>(error, "Vulkan binary semaphore creation failed", created.result);
			}

			binary_semaphore_handle handle = device->binarySemaphoreSlots.store(binary_semaphore_slot{
				.semaphore			   = created.value,
				.exportableHandleTypes = desc.exportableHandleTypes,
			});

			if (!handle.is_valid())
			{
				device->device.destroySemaphore(created.value, nullptr, device->dispatch);
				return fail_value<binary_semaphore_handle>(error, error_code::eOutOfHostMemory, "Vulkan binary semaphore handle tracking failed");
			}

			handle.index |= DeviceBinarySemaphoreBit;

			return return_value(handle, error);
		}

		bool vulkan_query_memory_budget(void * impl, heap_type heap, memory_budget_info * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.queryMemoryBudget");
			auto * device = static_cast<vulkan_device *>(impl);

			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "queryMemoryBudget output pointer is null");
			}

			const vk::PhysicalDeviceMemoryProperties memProps = device->phys.getMemoryProperties(device->dispatch);
			const bool wantDeviceLocal						  = heap == heap_type::eGpuLocal || heap == heap_type::eTransient;
			std::uint32_t heapIndex							  = 0;
			for (std::uint32_t i = 0; i < memProps.memoryHeapCount; ++i)
			{
				const bool deviceLocal = static_cast<bool>(azo::rhi::detail_rhi::at(memProps.memoryHeaps, i).flags & vk::MemoryHeapFlagBits::eDeviceLocal);
				if (deviceLocal == wantDeviceLocal)
				{
					heapIndex = i;
					break;
				}
			}

			azo::array<VmaBudget, VK_MAX_MEMORY_HEAPS> budgets{};
			vmaGetHeapBudgets(device->allocator, budgets.data());
			// memoryHeapCount never exceeds VK_MAX_MEMORY_HEAPS.
			// https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDeviceMemoryProperties.html
			// NOLINTBEGIN(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)
			const VmaBudget & budget = budgets[heapIndex];
			// NOLINTEND(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)

			out->heap						  = heap;
			out->budgetBytes				  = budget.budget;
			out->usageBytes					  = budget.usage;
			out->availableForReservationBytes = budget.budget > budget.usage ? budget.budget - budget.usage : 0;
			out->budgetIsPrecise			  = false;

			return succeed(error);
		}

		bool vulkan_set_residency_priority(void * impl, std::span<const residency_priority_desc> priorities, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.setResidencyPriority");
			auto * device = static_cast<vulkan_device *>(impl);
			for (const residency_priority_desc & desc : priorities)
			{
				if ((desc.buffer.is_valid()) && (resolve_buffer(device, desc.buffer) == nullptr))

				{
					return fail(error, error_code::eInvalidHandle, "setResidencyPriority with an invalid buffer handle");
				}

				if ((desc.texture.is_valid()) && (!resolve_texture(device, desc.texture)))

				{
					return fail(error, error_code::eInvalidHandle, "setResidencyPriority with an invalid texture handle");
				}
			}

			return succeed(error);
		}

		bool vulkan_calibrate_timestamp(void * impl, queue_type queueType, timestamp_calibration * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.vulkan.calibrateTimestamp");
			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "timestamp calibration output is null");
			}

			auto * device = static_cast<vulkan_device *>(impl);
			if (!device->caps.supportsTimestampCalibration)
			{
				return fail(error, error_code::eUnsupportedFeature, "VK_EXT_calibrated_timestamps is not available on this device");
			}

			vk::TimeDomainEXT hostDomain = vk::TimeDomainEXT::eDevice;
			if (!vulkan_calibration_domains(device->phys, device->dispatch, hostDomain))
			{
				return fail(error, error_code::eUnsupportedFeature, "the adapter cannot calibrate the device and host clocks together");
			}

			const azo::array<vk::CalibratedTimestampInfoEXT, 2> infos
			{
				{
					vk::CalibratedTimestampInfoEXT{ vk::TimeDomainEXT::eDevice },
					vk::CalibratedTimestampInfoEXT{ hostDomain },
				},
			};
			azo::array<std::uint64_t, 2> timestamps{};
			std::uint64_t maxDeviation	= 0;
			const vk::Result calibrated = device->device.getCalibratedTimestampsEXT(
				static_cast<std::uint32_t>(infos.size()), infos.data(), timestamps.data(), &maxDeviation, device->dispatch);
			if (calibrated != vk::Result::eSuccess)
			{
				return fail_native(error, "Vulkan timestamp calibration failed", calibrated);
			}

			out->queueType	  = queueType;
			out->gpuTimestamp = azo::rhi::detail_rhi::at(timestamps, 0);
#ifdef _WIN32
			static const double nanosPerTick = []
			{
				LARGE_INTEGER frequency{};
				return QueryPerformanceFrequency(&frequency) != 0 && frequency.QuadPart != 0 ? 1.0e9 / static_cast<double>(frequency.QuadPart) : 0.0;
			}();
			out->cpuTimestampNanoseconds = static_cast<std::uint64_t>(static_cast<double>(timestamps[1]) * nanosPerTick);
#else
			out->cpuTimestampNanoseconds = azo::rhi::detail_rhi::at(timestamps, 1);
#endif
			out->gpuPeriodNanoseconds = device->caps.timestampPeriodNanoseconds;
			out->calibrated			  = true;
			return succeed(error);
		}

	} // namespace vulkan

	rhi::result<vulkan_native_device> get_vulkan_native_device(rhi::device device)
	{
		if (device.get_graphics_api_id() != vulkan_api::Id)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_vulkan_native_device called on a non-Vulkan device",
			};
		}

		auto * impl =
			static_cast<vulkan::vulkan_device *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(device), vulkan::core_device_block()));
		if (impl == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_vulkan_native_device reached something other than a Vulkan device behind the facade",
			};
		}

		return vulkan_native_device{
			.instance			 = impl->instance,
			.physicalDevice		 = impl->phys,
			.device				 = impl->device,
			.graphicsQueue		 = impl->graphicsQueues.empty() ? vk::Queue{} : impl->graphicsQueues.front(),
			.graphicsQueueFamily = impl->graphicsFamily,
			.allocator			 = impl->allocator,
			.debugUtils			 = impl->debugUtils,
			.dispatch			 = &impl->dispatch,
		};
	}

	rhi::result<void> set_vulkan_device_surface(rhi::device device, vk::SurfaceKHR surface)
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.setDeviceSurface");
		if (device.get_graphics_api_id() != vulkan_api::Id)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "set_vulkan_device_surface called on a non-Vulkan device",
			};
		}

		auto * impl =
			static_cast<vulkan::vulkan_device *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(device), vulkan::core_device_block()));
		if (impl == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "set_vulkan_device_surface reached something other than a Vulkan device behind the facade",
			};
		}

		impl->ownedSurface = surface;

		return {};
	}

	rhi::result<vulkan_native_swapchain> get_vulkan_native_swapchain(rhi::swapchain swapchain)
	{
		auto * impl =
			static_cast<vulkan::vulkan_swapchain *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(swapchain), vulkan::swapchain_block()));
		if (impl == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_vulkan_native_swapchain called on a swapchain that is not a Vulkan one",
			};
		}

		const vulkan::swapchain_bundle & bundle = impl->bundle;

		return vulkan_native_swapchain{
			.swapchain		= bundle.Swapchain,
			.colorFormat	= bundle.ColorFormat,
			.depthFormat	= bundle.DepthFormat,
			.extent			= bundle.Extent,
			.images			= bundle.Images,
			.views			= bundle.Views,
			.depthImage		= bundle.DepthImage,
			.depthView		= bundle.DepthView,
			.presentMode	= bundle.PresentMode,
			.captureCapable = bundle.CaptureCapable,
		};
	}

	rhi::result<vk::Semaphore> get_vulkan_semaphore(const rhi::swapchain swapchain, binary_semaphore_handle semaphore)
	{
		const auto * impl =
			static_cast<vulkan::vulkan_swapchain *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(swapchain), vulkan::swapchain_block()));
		if (impl == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_vulkan_semaphore called on a swapchain that is not a Vulkan one",
			};
		}

		const std::uint32_t swapchainId = (semaphore.index >> vulkan::SwapchainIdShift) & vulkan::SwapchainIdMask;
		const std::uint32_t slot		= semaphore.index & vulkan::SwapchainSlotMask;
		if ((semaphore.index & vulkan::DeviceBinarySemaphoreBit) != 0 || swapchainId != impl->id || slot >= impl->semaphores.size())
		{
			return rhi::error{
				.code	 = error_code::eInvalidHandle,
				.message = "swapchain semaphore handle out of range",
			};
		}

		return impl
			->semaphores[slot]; // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): An out of range slot returns eInvalidHandle above.
	}

	vk::CommandBuffer get_vulkan_command_buffer(command_list commandList)
	{
		const auto * impl = static_cast<vulkan::vulkan_command_list *>(
			detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(commandList), vulkan::render_command_block()));

		return impl != nullptr ? impl->buffer : vk::CommandBuffer{};
	}

	vk::CommandPool get_vulkan_command_pool(command_pool commandPool)
	{
		const auto * impl = static_cast<vulkan::vulkan_command_pool *>(
			detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(commandPool), vulkan::command_pool_block()));

		return impl != nullptr ? impl->pool : vk::CommandPool{};
	}

	rhi::result<native::vulkan_queue_view> get_vulkan_queue_view(rhi::queue queue)
	{
		const auto * impl = static_cast<vulkan::vulkan_queue *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(queue), vulkan::queue_block()));
		if (impl == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_vulkan_queue_view called on a queue that is not a Vulkan one",
			};
		}

		return native::vulkan_queue_view{
			.queue		 = impl->queue,
			.familyIndex = impl->familyIndex,
		};
	}

	rhi::result<void> register_vulkan_backend(graphics_api_registry & registry) AZO_NOEXCEPT
	{
		backend_create_info info{};
		info.info.canonicalName		   = vulkan_api::CanonicalName;
		info.info.displayName		   = vulkan_api::DisplayName;
		info.info.apiVersionMajor	   = 1;
		info.info.apiVersionMinor	   = 3;
		info.info.supportsSurfaces	   = true;
		info.info.supportsDebugMarkers = true;
		info.createInstance			   = &vulkan::vulkan_create_instance;

		return registry.Register<vulkan_api>(info);
	}

	template <>
	rhi::result<unique_device> create_device<vulkan_api>(const device_desc & desc)
	{
		if (const rhi::result<void> checked = detail_rhi::check_device_desc(desc); !checked)
		{
			return checked.get_error();
		}

		rhi::error error{};
		const instance_desc instanceDesc				  = instance_desc_for_device(desc);
		std::unique_ptr<vulkan::vulkan_instance> instance = vulkan::build_instance(instanceDesc, &error);
		if (!instance)
		{
			return error;
		}

		vulkan::vulkan_instance * instanceRaw = instance.get();
		void * device						  = vulkan::make_owned_device(instanceRaw, desc, &error);
		if (device == nullptr)
		{
			return error;
		}

		static_cast<vulkan::vulkan_device *>(device)->ownedInstance = std::move(instance);
		void * deviceImpl											= device;
		backend_block_set * blocks									= detail_rhi::resolve_device_blocks(deviceImpl, desc, &error);
		if (blocks == nullptr)
		{
			detail_rhi::release_undrivable_device(deviceImpl);
			return error;
		}

		return detail_rhi::facade_builder::make_unique_device(deviceImpl, blocks);
	}

	namespace native
	{
		vulkan_command_list_view native_access<vulkan_api>::make_command_list_view(void * commandListImpl) AZO_NOEXCEPT
		{
			const auto * impl = static_cast<vulkan::vulkan_command_list *>(detail_rhi::native_impl_of(commandListImpl, vulkan::render_command_block()));

			return vulkan_command_list_view{ .commandBuffer = impl != nullptr ? impl->buffer : vk::CommandBuffer{} };
		}
	} // namespace native

} // namespace azo::rhi
