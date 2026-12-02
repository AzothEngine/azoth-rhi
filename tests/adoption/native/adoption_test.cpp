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
#include "azoth/rhi/builders/device_builder.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/rhi/native/device_config.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint> // NOLINT
#include <string_view>
#include <utility>

#ifdef AZOTH_RHI_TEST_ADOPTION_VULKAN
	#include "azoth/rhi/native/vulkan_config.hpp"
	#include "azoth/rhi/native/vulkan_native.hpp"

	#include "__backends/vulkan/enumeration.hpp"

	#include <vulkan/vulkan.hpp>
#endif
#ifdef AZOTH_RHI_TEST_ADOPTION_METAL
	#include "azoth/rhi/native/metal_config.hpp"
	#include "azoth/rhi/native/metal_native.hpp"

	#include "conformance/samples.hpp"

	#include <Metal/MTLBuffer.hpp>
	#include <Metal/MTLResource.hpp>
#endif
#ifdef AZOTH_RHI_TEST_ADOPTION_D3D12
	#include "azoth/rhi/native/d3d12_native.hpp"
#endif

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

#ifdef AZOTH_RHI_TEST_ADOPTION_VULKAN
	TEST(VulkanEnumeration, RetriesWithAFreshCountAfterAnIncompleteFill)
	{
		std::uint32_t calls	  = 0;
		const auto enumerated = rhi::vulkan::enumerate<std::uint32_t>(
			[&](std::uint32_t * count, std::uint32_t * values)
			{
				switch (++calls)
				{
				case 1:
					EXPECT_EQ(values, nullptr);
					*count = 1;
					return vk::Result::eSuccess;
				case 2:
					EXPECT_NE(values, nullptr);
					EXPECT_EQ(*count, 1u);
					values[0] = 3;
					return vk::Result::eIncomplete;
				case 3:
					EXPECT_EQ(values, nullptr);
					*count = 2;
					return vk::Result::eSuccess;
				case 4:
					EXPECT_NE(values, nullptr);
					EXPECT_EQ(*count, 2u);
					values[0] = 7;
					values[1] = 11;
					return vk::Result::eSuccess;
				default: return vk::Result::eErrorUnknown;
				}
			});
		EXPECT_EQ(enumerated.result, vk::Result::eSuccess);
		ASSERT_EQ(enumerated.value.size(), 2u);
		EXPECT_EQ(enumerated.value[0], 7u);
		EXPECT_EQ(enumerated.value[1], 11u);
		EXPECT_EQ(calls, 4u);
	}

	TEST(VulkanEnumeration, ShrinksToTheSuccessfulFillCount)
	{
		std::uint32_t calls	  = 0;
		const auto enumerated = rhi::vulkan::enumerate<std::byte, std::size_t>(
			[&](std::size_t * count, std::byte * values)
			{
				++calls;

				if (values == nullptr)
				{
					*count = 4;
					return vk::Result::eSuccess;
				}

				EXPECT_EQ(*count, 4u);
				values[0] = std::byte{ 7 };
				*count	  = 1;
				return vk::Result::eSuccess;
			});
		EXPECT_EQ(enumerated.result, vk::Result::eSuccess);
		ASSERT_EQ(enumerated.value.size(), 1u);
		EXPECT_EQ(enumerated.value[0], std::byte{ 7 });
		EXPECT_EQ(calls, 2u);
	}

	TEST(VulkanEnumeration, DoesNotFillAnEmptyEnumeration)
	{
		std::uint32_t calls	  = 0;
		const auto enumerated = rhi::vulkan::enumerate<std::uint32_t>(
			[&](std::uint32_t * count, std::uint32_t * values)
			{
				++calls;
				EXPECT_EQ(values, nullptr);
				*count = 0;
				return vk::Result::eSuccess;
			});
		EXPECT_EQ(enumerated.result, vk::Result::eSuccess);
		EXPECT_TRUE(enumerated.value.empty());
		EXPECT_EQ(calls, 1u);
	}

	TEST(VulkanEnumeration, ReturnsACountQueryErrorWithoutFilling)
	{
		std::uint32_t calls	  = 0;
		const auto enumerated = rhi::vulkan::enumerate<std::uint32_t>(
			[&](std::uint32_t *, std::uint32_t * values)
			{
				++calls;
				EXPECT_EQ(values, nullptr);
				return vk::Result::eErrorOutOfHostMemory;
			});
		EXPECT_EQ(enumerated.result, vk::Result::eErrorOutOfHostMemory);
		EXPECT_TRUE(enumerated.value.empty());
		EXPECT_EQ(calls, 1u);
	}

	TEST(VulkanEnumeration, ReturnsAFillErrorWithoutRetrying)
	{
		std::uint32_t calls	  = 0;
		const auto enumerated = rhi::vulkan::enumerate<std::uint32_t>(
			[&](std::uint32_t * count, std::uint32_t * values)
			{
				++calls;

				if (values == nullptr)
				{
					*count = 2;
					return vk::Result::eSuccess;
				}

				return vk::Result::eErrorDeviceLost;
			});
		EXPECT_EQ(enumerated.result, vk::Result::eErrorDeviceLost);
		EXPECT_EQ(calls, 2u);
	}
#endif

	// Plain TESTs skip AZO_RHI_BACKEND_SUITE selection so device creation checks the backend here.
	template <rhi::graphics_api_tag Api>
	[[nodiscard]] bool api_is_selected() AZO_NOEXCEPT
	{
		const test::backend * backend = test::find_backend(Api::Id);

		return backend != nullptr && test::backend_is_selected(backend->shortName);
	}

	template <rhi::graphics_api_tag Api>
	[[nodiscard]] rhi::result<rhi::unique_device> make_device()
	{
		if (!api_is_selected<Api>())
		{
			return rhi::error{
				.code	 = rhi::error_code::eUnsupportedFeature,
				.message = "this backend is not among the ones this run was asked for",
			};
		}

		static constexpr azo::array preferred{ rhi::device_feature::eSamplerYcbcrConversion };

		rhi::device_desc desc{};
		desc.validation		   = rhi::validation_mode::eDeveloper;
		desc.preferredFeatures = preferred;

		return rhi::create_device<Api>(desc);
	}

#if defined(AZOTH_RHI_TEST_ADOPTION_VULKAN) || defined(AZOTH_RHI_TEST_ADOPTION_METAL)

	template <rhi::graphics_api_tag Api, class Config>
	[[nodiscard]] rhi::result<rhi::unique_device> create_with(const rhi::graphics_api_id key, const Config & config)
	{
		if (!api_is_selected<Api>())
		{
			return rhi::error{
				.code	 = rhi::error_code::eUnsupportedFeature,
				.message = "this backend is not among the ones this run was asked for",
			};
		}

		const azo::array entries
		{
			rhi::device_config_entry{
				.api	= key,
				.config = &config,
			},
		};

		rhi::device_desc desc{};
		desc.validation		= rhi::validation_mode::eDeveloper;
		desc.backendConfigs = entries;

		return rhi::create_device<Api>(desc);
	}

#endif

	template <rhi::graphics_api_tag Api>
	class selected_api_test : public testing::Test
	{
	protected:
		void SetUp() override
		{
			if (!api_is_selected<Api>())
			{
				GTEST_SKIP() << "this backend is not among the ones AZOTH_RHI_TEST_BACKENDS asked for";
			}

			const auto plain = make_device<Api>();
			if (!plain.has_value())
			{
				const test::backend * backend = test::find_backend(Api::Id);
				if (test::backend_is_required(backend->shortName) && !test::no_adapter_here(plain.get_error()))
				{
					FAIL() << backend->displayName << " is required but produced no device: " << test::describe(plain.get_error());
				}

				GTEST_SKIP() << backend->displayName << " produced no device on this machine: " << test::describe(plain.get_error());
			}
		}
	};

#ifdef AZOTH_RHI_TEST_ADOPTION_VULKAN
	using vulkan_config_block = selected_api_test<rhi::vulkan_api>;
#endif
#ifdef AZOTH_RHI_TEST_ADOPTION_METAL3
	using metal_config_block = selected_api_test<rhi::metal_api>;
#endif
#ifdef AZOTH_RHI_TEST_ADOPTION_METAL4
	using metal4_config_block = selected_api_test<rhi::metal4_api>;
#endif

#if defined(AZOTH_RHI_TEST_ADOPTION_VULKAN) || defined(AZOTH_RHI_TEST_ADOPTION_METAL) || defined(AZOTH_RHI_TEST_ADOPTION_D3D12)

	template <rhi::graphics_api_tag Api, class FromView, class FromAccessor>
	void expect_a_native_scope_sees_the_backends_own_command_list(FromView fromView, FromAccessor fromAccessor)
	{
		rhi::result<rhi::unique_device> created = make_device<Api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no device for this backend on this machine: " << test::describe(created.get_error());
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		rhi::error error{};
		rhi::command_pool pool = device.create_command_pool(rhi::command_pool_desc{ .queueType = rhi::queue_type::eGraphics }, error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.nativeScope", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		ASSERT_TRUE(static_cast<bool>(fromAccessor(list))) << "the accessor reports no native command list for an open recording";

		bool ran = false;
		EXPECT_TRUE(test::ok(list.modify_native<Api>(rhi::native_mutation_desc{},
								 [&](const auto & view)
								 {
									 ran = true;
									 EXPECT_EQ(fromView(view), fromAccessor(list))
										 << "the native scope handed back an object the accessor for the same command list does not agree with, which is what "
											"casting the facade impl without resolving the validation decorator produces";
								 },
								 error),
			error));
		EXPECT_TRUE(ran) << "the callback the scope brackets never ran";
		EXPECT_TRUE(test::ok(list.end(error), error));
	}

#endif

#ifdef AZOTH_RHI_TEST_ADOPTION_VULKAN

	TEST(VulkanAdoption, AdoptsAnImageAViewAndASamplerAndLeavesThemForTheCallerToDestroy)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		const rhi::result<rhi::vulkan_native_device> native = rhi::get_vulkan_native_device(device);
		ASSERT_TRUE(native.has_value()) << "a Vulkan device did not hand back its native handles";

		const vk::Device vkDevice						   = native.value().device;
		const vk::detail::DispatchLoaderDynamic & dispatch = *native.value().dispatch;

		vk::ImageCreateInfo imageInfo{};
		imageInfo.imageType		= vk::ImageType::e2D;
		imageInfo.format		= vk::Format::eR8G8B8A8Unorm;
		imageInfo.extent		= vk::Extent3D{ 4, 4, 1 };
		imageInfo.mipLevels		= 1;
		imageInfo.arrayLayers	= 1;
		imageInfo.samples		= vk::SampleCountFlagBits::e1;
		imageInfo.tiling		= vk::ImageTiling::eOptimal;
		imageInfo.usage			= vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst;
		imageInfo.sharingMode	= vk::SharingMode::eExclusive;
		imageInfo.initialLayout = vk::ImageLayout::eUndefined;

		const auto createdImage = vkDevice.createImage(imageInfo, nullptr, dispatch);
		ASSERT_EQ(createdImage.result, vk::Result::eSuccess);
		const vk::Image image = createdImage.value;

		const vk::MemoryRequirements requirements			 = vkDevice.getImageMemoryRequirements(image, dispatch);
		const vk::PhysicalDeviceMemoryProperties memoryProps = native.value().physicalDevice.getMemoryProperties(dispatch);

		std::uint32_t typeIndex = 0;
		bool foundType			= false;
		for (std::uint32_t i = 0; i < memoryProps.memoryTypeCount; ++i)
		{
			if ((requirements.memoryTypeBits & (1u << i)) != 0)
			{
				typeIndex = i;
				foundType = true;
				break;
			}
		}

		ASSERT_TRUE(foundType) << "no memory type accepts this image";

		const auto allocated = vkDevice.allocateMemory(vk::MemoryAllocateInfo(requirements.size, typeIndex), nullptr, dispatch);
		ASSERT_EQ(allocated.result, vk::Result::eSuccess);
		const vk::DeviceMemory memory = allocated.value;
		ASSERT_EQ(vkDevice.bindImageMemory(image, memory, 0, dispatch), vk::Result::eSuccess);

		vk::ImageViewCreateInfo viewInfo{};
		viewInfo.image			  = image;
		viewInfo.viewType		  = vk::ImageViewType::e2D;
		viewInfo.format			  = vk::Format::eR8G8B8A8Unorm;
		viewInfo.subresourceRange = vk::ImageSubresourceRange{ vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 };

		const auto createdView = vkDevice.createImageView(viewInfo, nullptr, dispatch);
		ASSERT_EQ(createdView.result, vk::Result::eSuccess);
		const vk::ImageView view = createdView.value;

		const auto createdSampler = vkDevice.createSampler(vk::SamplerCreateInfo{}, nullptr, dispatch);
		ASSERT_EQ(createdSampler.result, vk::Result::eSuccess);
		const vk::Sampler sampler = createdSampler.value;

		rhi::texture_desc textureDesc{};
		textureDesc.width  = 4;
		textureDesc.height = 4;
		textureDesc.format = rhi::format::eRGBA8UNorm;
		textureDesc.usage  = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled) | rhi::texture_usage::eCopyDst;

		rhi::error error{};
		const rhi::texture_handle adoptedTexture =
			device.adopt_texture<rhi::vulkan_api>(rhi::native_texture<rhi::vulkan_api>{ .image = image }, { .desc = textureDesc }, error);
		ASSERT_TRUE(adoptedTexture.is_valid()) << error.message;

		const rhi::texture_view_handle adoptedView = device.adopt_texture_view<rhi::vulkan_api>(rhi::native_texture_view<rhi::vulkan_api>{ .view = view },
			{
				.texture = adoptedTexture,
				.format	 = rhi::format::eRGBA8UNorm,
			},
			error);
		ASSERT_TRUE(adoptedView.is_valid()) << error.message;

		const rhi::sampler_handle adoptedSampler = device.adopt_sampler<rhi::vulkan_api>(rhi::native_sampler<rhi::vulkan_api>{ .sampler = sampler }, {}, error);
		ASSERT_TRUE(adoptedSampler.is_valid()) << error.message;

		rhi::native_texture<rhi::vulkan_api> readBack{};
		EXPECT_TRUE(device.get_native_texture<rhi::vulkan_api>(adoptedTexture, readBack, error)) << error.message;
		EXPECT_EQ(readBack.image, image) << "the native read handed back a different image than was adopted";

		EXPECT_TRUE(device.destroy(adoptedView, {}, &error)) << error.message;
		EXPECT_TRUE(device.destroy(adoptedSampler, {}, &error)) << error.message;
		EXPECT_TRUE(device.destroy(adoptedTexture, {}, &error)) << error.message;

		vkDevice.destroySampler(sampler, nullptr, dispatch);
		vkDevice.destroyImageView(view, nullptr, dispatch);
		vkDevice.destroyImage(image, nullptr, dispatch);
		vkDevice.freeMemory(memory, nullptr, dispatch);

		if (device.get_caps().reportsValidationMessageCounts)
		{
			EXPECT_EQ(device.get_validation_message_counts().errors, 0u)
				<< "adoption produced Vulkan validation errors, which is what freeing an adopted object looks like from here";
		}
	}

	TEST(VulkanAdoption, RepeatedAdoptAndDestroyReturnsTheSlots)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		const rhi::result<rhi::vulkan_native_device> native = rhi::get_vulkan_native_device(device);
		ASSERT_TRUE(native.has_value());

		const vk::Device vkDevice						   = native.value().device;
		const vk::detail::DispatchLoaderDynamic & dispatch = *native.value().dispatch;

		const auto createdSampler = vkDevice.createSampler(vk::SamplerCreateInfo{}, nullptr, dispatch);
		ASSERT_EQ(createdSampler.result, vk::Result::eSuccess);
		const vk::Sampler sampler = createdSampler.value;

		rhi::error error{};
		for (int round = 0; round < 8; ++round)
		{
			const rhi::sampler_handle adopted = device.adopt_sampler<rhi::vulkan_api>(rhi::native_sampler<rhi::vulkan_api>{ .sampler = sampler }, {}, error);
			ASSERT_TRUE(adopted.is_valid()) << "round " << round << ": " << error.message;
			ASSERT_TRUE(device.destroy(adopted, {}, &error)) << "round " << round << ": " << error.message;
		}

		vkDevice.destroySampler(sampler, nullptr, dispatch);
	}

	TEST(VulkanAdoption, AdoptsATimelineSemaphore)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		const rhi::result<rhi::vulkan_native_device> native = rhi::get_vulkan_native_device(device);
		ASSERT_TRUE(native.has_value());

		const vk::Device vkDevice						   = native.value().device;
		const vk::detail::DispatchLoaderDynamic & dispatch = *native.value().dispatch;

		const vk::SemaphoreTypeCreateInfo typeInfo(vk::SemaphoreType::eTimeline, 7);
		const auto createdSemaphore = vkDevice.createSemaphore(vk::SemaphoreCreateInfo({}, &typeInfo), nullptr, dispatch);
		ASSERT_EQ(createdSemaphore.result, vk::Result::eSuccess);
		const vk::Semaphore semaphore = createdSemaphore.value;

		rhi::error error{};
		const rhi::timeline_handle adopted = device.adopt_timeline<rhi::vulkan_api>(rhi::native_timeline<rhi::vulkan_api>{ .semaphore = semaphore }, {}, error);
		ASSERT_TRUE(adopted.is_valid()) << error.message;

		std::uint64_t value = 0;
		EXPECT_TRUE(device.get_queue(rhi::queue_type::eGraphics).get_completed_value(adopted, value, error)) << error.message;
		EXPECT_EQ(value, 7u) << "an adopted timeline did not carry the value its producer left it at";

		EXPECT_TRUE(device.destroy(adopted, {}, &error)) << error.message;
		vkDevice.destroySemaphore(semaphore, nullptr, dispatch);
	}

	TEST(VulkanAdoption, RefusesAPayloadCarryingNoObject)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		rhi::error error{};
		const rhi::sampler_handle adopted = device.adopt_sampler<rhi::vulkan_api>(rhi::native_sampler<rhi::vulkan_api>{}, {}, error);
		EXPECT_FALSE(adopted.is_valid()) << "a null VkSampler was adopted anyway";
		EXPECT_NE(error.code, rhi::error_code::eOk);
	}

	TEST(VulkanAdoption, RefusesAViewNamingATextureThisDeviceNeverHandedOut)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		const rhi::result<rhi::vulkan_native_device> native = rhi::get_vulkan_native_device(device);
		ASSERT_TRUE(native.has_value());

		rhi::error error{};
		const rhi::texture_view_handle adopted = device.adopt_texture_view<rhi::vulkan_api>(
			rhi::native_texture_view<rhi::vulkan_api>{ .view = vk::ImageView{} }, { .texture = rhi::texture_handle{} }, error);
		EXPECT_FALSE(adopted.is_valid()) << "a view naming no texture was adopted anyway";
		EXPECT_NE(error.code, rhi::error_code::eOk);
	}

	TEST(VulkanAdoption, AdoptsAVideoFrameViewAndSamplerCarryingAConversion)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();
		if (!device.get_caps().supportsSamplerYcbcrConversion)
		{
			GTEST_SKIP() << "this adapter has no Y'CbCr conversion, so there is nothing to adopt one of";
		}

		const rhi::result<rhi::vulkan_native_device> native = rhi::get_vulkan_native_device(device);
		ASSERT_TRUE(native.has_value());

		const vk::Device vkDevice						   = native.value().device;
		const vk::detail::DispatchLoaderDynamic & dispatch = *native.value().dispatch;

		vk::SamplerYcbcrConversionCreateInfo conversionInfo{};
		conversionInfo.format		= vk::Format::eG8B8R82Plane420Unorm;
		conversionInfo.ycbcrModel	= vk::SamplerYcbcrModelConversion::eYcbcr709;
		conversionInfo.ycbcrRange	= vk::SamplerYcbcrRange::eItuNarrow;
		conversionInfo.chromaFilter = vk::Filter::eLinear;

		const auto createdConversion = vkDevice.createSamplerYcbcrConversion(conversionInfo, nullptr, dispatch);
		ASSERT_EQ(createdConversion.result, vk::Result::eSuccess);
		const vk::SamplerYcbcrConversion conversion = createdConversion.value;

		vk::ImageCreateInfo imageInfo{};
		imageInfo.imageType		= vk::ImageType::e2D;
		imageInfo.format		= vk::Format::eG8B8R82Plane420Unorm;
		imageInfo.extent		= vk::Extent3D{ 4, 4, 1 };
		imageInfo.mipLevels		= 1;
		imageInfo.arrayLayers	= 1;
		imageInfo.samples		= vk::SampleCountFlagBits::e1;
		imageInfo.tiling		= vk::ImageTiling::eOptimal;
		imageInfo.usage			= vk::ImageUsageFlagBits::eSampled;
		imageInfo.sharingMode	= vk::SharingMode::eExclusive;
		imageInfo.initialLayout = vk::ImageLayout::eUndefined;

		const auto createdImage = vkDevice.createImage(imageInfo, nullptr, dispatch);
		ASSERT_EQ(createdImage.result, vk::Result::eSuccess);
		const vk::Image image = createdImage.value;

		const vk::MemoryRequirements requirements			 = vkDevice.getImageMemoryRequirements(image, dispatch);
		const vk::PhysicalDeviceMemoryProperties memoryProps = native.value().physicalDevice.getMemoryProperties(dispatch);

		std::uint32_t typeIndex = 0;
		bool foundType			= false;
		for (std::uint32_t i = 0; i < memoryProps.memoryTypeCount; ++i)
		{
			if ((requirements.memoryTypeBits & (1u << i)) != 0)
			{
				typeIndex = i;
				foundType = true;
				break;
			}
		}

		ASSERT_TRUE(foundType);

		const auto allocated = vkDevice.allocateMemory(vk::MemoryAllocateInfo(requirements.size, typeIndex), nullptr, dispatch);
		ASSERT_EQ(allocated.result, vk::Result::eSuccess);
		const vk::DeviceMemory memory = allocated.value;
		ASSERT_EQ(vkDevice.bindImageMemory(image, memory, 0, dispatch), vk::Result::eSuccess);

		vk::SamplerYcbcrConversionInfo conversionLink{};
		conversionLink.conversion = conversion;

		vk::ImageViewCreateInfo viewInfo{};
		viewInfo.pNext			  = &conversionLink;
		viewInfo.image			  = image;
		viewInfo.viewType		  = vk::ImageViewType::e2D;
		viewInfo.format			  = vk::Format::eG8B8R82Plane420Unorm;
		viewInfo.subresourceRange = vk::ImageSubresourceRange{ vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 };

		const auto createdView = vkDevice.createImageView(viewInfo, nullptr, dispatch);
		ASSERT_EQ(createdView.result, vk::Result::eSuccess);
		const vk::ImageView view = createdView.value;

		vk::SamplerCreateInfo samplerInfo{};
		samplerInfo.pNext		 = &conversionLink;
		samplerInfo.magFilter	 = vk::Filter::eLinear;
		samplerInfo.minFilter	 = vk::Filter::eLinear;
		samplerInfo.addressModeU = vk::SamplerAddressMode::eClampToEdge;
		samplerInfo.addressModeV = vk::SamplerAddressMode::eClampToEdge;
		samplerInfo.addressModeW = vk::SamplerAddressMode::eClampToEdge;

		const auto createdSampler = vkDevice.createSampler(samplerInfo, nullptr, dispatch);
		ASSERT_EQ(createdSampler.result, vk::Result::eSuccess);
		const vk::Sampler sampler = createdSampler.value;

		rhi::texture_desc textureDesc{};
		textureDesc.width  = 4;
		textureDesc.height = 4;
		textureDesc.format = rhi::format::eG8B8R8Biplanar420UNorm;
		textureDesc.usage  = rhi::texture_usage::eSampled;

		rhi::error error{};
		const rhi::texture_handle adoptedTexture =
			device.adopt_texture<rhi::vulkan_api>(rhi::native_texture<rhi::vulkan_api>{ .image = image }, { .desc = textureDesc }, error);
		ASSERT_TRUE(adoptedTexture.is_valid()) << error.message;

		const rhi::texture_view_handle adoptedView = device.adopt_texture_view<rhi::vulkan_api>(rhi::native_texture_view<rhi::vulkan_api>{ .view = view },
			{
				.texture = adoptedTexture,
				.format	 = rhi::format::eG8B8R8Biplanar420UNorm,
			},
			error);
		ASSERT_TRUE(adoptedView.is_valid()) << error.message;

		const rhi::sampler_handle adoptedSampler = device.adopt_sampler<rhi::vulkan_api>(rhi::native_sampler<rhi::vulkan_api>{ .sampler = sampler }, {}, error);
		ASSERT_TRUE(adoptedSampler.is_valid()) << error.message;

		const azo::array immutable{ adoptedSampler };
		const azo::array bindings
		{
			rhi::descriptor_binding{
				.binding		   = 0,
				.type			   = rhi::descriptor_type::eCombinedImageSampler,
				.count			   = 1,
				.stages			   = rhi::shader_stage::eFragment,
				.immutableSamplers = immutable,
			},
		};

		const rhi::descriptor_set_layout_handle layout = device.create_descriptor_set_layout(rhi::descriptor_set_layout_desc{ .bindings = bindings }, error);
		EXPECT_TRUE(layout.is_valid()) << "a layout baking in an adopted Y'CbCr sampler was refused: " << error.message;

		if (layout.is_valid())
		{
			EXPECT_TRUE(device.destroy(layout, {}, &error)) << error.message;
		}

		EXPECT_TRUE(device.destroy(adoptedSampler, {}, &error)) << error.message;
		EXPECT_TRUE(device.destroy(adoptedView, {}, &error)) << error.message;
		EXPECT_TRUE(device.destroy(adoptedTexture, {}, &error)) << error.message;

		vkDevice.destroySampler(sampler, nullptr, dispatch);
		vkDevice.destroyImageView(view, nullptr, dispatch);
		vkDevice.destroyImage(image, nullptr, dispatch);
		vkDevice.freeMemory(memory, nullptr, dispatch);
		vkDevice.destroySamplerYcbcrConversion(conversion, nullptr, dispatch);

		if (device.get_caps().reportsValidationMessageCounts)
		{
			EXPECT_EQ(device.get_validation_message_counts().errors, 0u) << "adopting a video frame tripped Vulkan validation";
		}
	}

	namespace
	{
		struct owned_image final
		{
			vk::Image image;
			vk::DeviceMemory memory;
		};

		[[nodiscard]] owned_image make_image(const vk::Device vkDevice, const vk::PhysicalDevice phys, const vk::detail::DispatchLoaderDynamic & dispatch)
		{
			vk::ImageCreateInfo imageInfo{};
			imageInfo.imageType		= vk::ImageType::e2D;
			imageInfo.format		= vk::Format::eR8G8B8A8Unorm;
			imageInfo.extent		= vk::Extent3D{ 4, 4, 1 };
			imageInfo.mipLevels		= 1;
			imageInfo.arrayLayers	= 1;
			imageInfo.samples		= vk::SampleCountFlagBits::e1;
			imageInfo.tiling		= vk::ImageTiling::eOptimal;
			imageInfo.usage			= vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferSrc | vk::ImageUsageFlagBits::eTransferDst;
			imageInfo.sharingMode	= vk::SharingMode::eExclusive;
			imageInfo.initialLayout = vk::ImageLayout::eUndefined;

			const auto created = vkDevice.createImage(imageInfo, nullptr, dispatch);
			if (created.result != vk::Result::eSuccess)
			{
				return {};
			}

			const vk::MemoryRequirements requirements	   = vkDevice.getImageMemoryRequirements(created.value, dispatch);
			const vk::PhysicalDeviceMemoryProperties props = phys.getMemoryProperties(dispatch);

			std::uint32_t typeIndex = 0;
			for (std::uint32_t i = 0; i < props.memoryTypeCount; ++i)
			{
				if ((requirements.memoryTypeBits & (1u << i)) != 0)
				{
					typeIndex = i;
					break;
				}
			}

			const auto allocated = vkDevice.allocateMemory(vk::MemoryAllocateInfo(requirements.size, typeIndex), nullptr, dispatch);
			if (allocated.result != vk::Result::eSuccess)
			{
				vkDevice.destroyImage(created.value, nullptr, dispatch);
				return {};
			}

			AZO_DISCARD(vkDevice.bindImageMemory(created.value, allocated.value, 0, dispatch));

			return owned_image{
				.image	= created.value,
				.memory = allocated.value,
			};
		}

		[[nodiscard]] rhi::texture_desc shared_texture_desc()
		{
			rhi::texture_desc desc{};
			desc.width	= 4;
			desc.height = 4;
			desc.format = rhi::format::eRGBA8UNorm;
			desc.usage	= rhi::flags<rhi::texture_usage>(rhi::texture_usage::eSampled) | rhi::texture_usage::eCopySrc | rhi::texture_usage::eCopyDst;

			return desc;
		}
	} // namespace

	TEST(VulkanAdoption, ABarrierNamingTheDeclaredStateAndFamilyIsAccepted)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		const rhi::result<rhi::vulkan_native_device> native = rhi::get_vulkan_native_device(device);
		ASSERT_TRUE(native.has_value());

		const vk::Device vkDevice						   = native.value().device;
		const vk::detail::DispatchLoaderDynamic & dispatch = *native.value().dispatch;
		const owned_image produced						   = make_image(vkDevice, native.value().physicalDevice, dispatch);
		ASSERT_TRUE(static_cast<bool>(produced.image));

		const rhi::resource_state arrived
		{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};

		rhi::error error{};
		const rhi::texture_handle adopted = device.adopt_texture<rhi::vulkan_api>(rhi::native_texture<rhi::vulkan_api>{ .image = produced.image },
			{
				.desc			  = shared_texture_desc(),
				.initialState	  = arrived,
				.initialOwnership = {
					.op			 = rhi::ownership_op::eAcquire,
					.counterpart = rhi::queue_type::eCompute,
				},
			},
			error);
		ASSERT_TRUE(adopted.is_valid()) << error.message;

		rhi::command_pool pool = device.create_command_pool({ .queueType = rhi::queue_type::eGraphics }, error);
		ASSERT_TRUE(pool.is_valid()) << error.message;
		rhi::command_list list = pool.allocate("azoth.rhi.test.adoptedAcquire", error);
		ASSERT_TRUE(list.is_valid()) << error.message;
		ASSERT_TRUE(list.begin(error)) << error.message;

		const azo::array acquire
		{
			rhi::texture_barrier{
				.texture = adopted,
				.before	 = arrived,
				.after	 = {
					.use	= rhi::resource_use::eCopySrc,
					.stages = rhi::stage::eCopy,
				},
				.ownership = {
					.op			 = rhi::ownership_op::eAcquire,
					.counterpart = rhi::queue_type::eCompute,
				},
			},
		};

		EXPECT_TRUE(list.barriers(rhi::barrier_batch{ .textures = acquire }, error))
			<< "a barrier naming exactly what the adoption declared was refused: " << error.message;

		AZO_DISCARD(list.end(error));
		EXPECT_TRUE(device.destroy(adopted, {}, &error)) << error.message;

		vkDevice.destroyImage(produced.image, nullptr, dispatch);
		vkDevice.freeMemory(produced.memory, nullptr, dispatch);
	}

	TEST(VulkanAdoption, ABarrierNamingAStateTheObjectDidNotArriveInIsRefused)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned							= std::move(created).value();
		rhi::device device									= owned.get();
		const rhi::result<rhi::vulkan_native_device> native = rhi::get_vulkan_native_device(device);
		ASSERT_TRUE(native.has_value());

		const vk::Device vkDevice						   = native.value().device;
		const vk::detail::DispatchLoaderDynamic & dispatch = *native.value().dispatch;
		const owned_image produced						   = make_image(vkDevice, native.value().physicalDevice, dispatch);
		ASSERT_TRUE(static_cast<bool>(produced.image));

		const rhi::resource_state arrived
		{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};

		rhi::error error{};
		const rhi::texture_handle adopted = device.adopt_texture<rhi::vulkan_api>(rhi::native_texture<rhi::vulkan_api>{ .image = produced.image },
			{
				.desc		  = shared_texture_desc(),
				.initialState = arrived,
			},
			error);
		ASSERT_TRUE(adopted.is_valid()) << error.message;

		rhi::command_pool pool = device.create_command_pool({ .queueType = rhi::queue_type::eGraphics }, error);
		ASSERT_TRUE(pool.is_valid()) << error.message;
		rhi::command_list list = pool.allocate("azoth.rhi.test.adoptedWrongState", error);
		ASSERT_TRUE(list.is_valid()) << error.message;
		ASSERT_TRUE(list.begin(error)) << error.message;

		const azo::array wrong
		{
			rhi::texture_barrier{
				.texture = adopted,
				.before	 = {
					.use	= rhi::resource_use::eSampledRead,
					.stages = rhi::stage::eFragmentShading,
				},
				.after = {
					.use	= rhi::resource_use::eCopySrc,
					.stages = rhi::stage::eCopy,
				},
			},
		};

		// Claims are judged at submit. An earlier list in that submit could leave the object in the claimed state.
		ASSERT_TRUE(list.barriers(rhi::barrier_batch{ .textures = wrong }, error)) << error.message;
		ASSERT_TRUE(list.end(error)) << error.message;

		rhi::queue queue = device.get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(queue.is_valid()) << error.message;
		azo::array<const rhi::command_list *, 1> lists{ &list };
		EXPECT_FALSE(queue.submit(rhi::submit_desc{ .commandLists = lists }, error))
			<< "a barrier claiming a state the object never arrived in was submitted, so the declaration is not read";
		EXPECT_NE(std::string_view(error.message != nullptr ? error.message : "").find("did not arrive in"), std::string_view::npos)
			<< "the submit was refused for another reason: " << error.message;
		EXPECT_TRUE(device.destroy(adopted, {}, &error)) << error.message;

		vkDevice.destroyImage(produced.image, nullptr, dispatch);
		vkDevice.freeMemory(produced.memory, nullptr, dispatch);
	}

	TEST(VulkanAdoption, ABarrierReleasingFromTheWrongFamilyIsRefused)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned							= std::move(created).value();
		rhi::device device									= owned.get();
		const rhi::result<rhi::vulkan_native_device> native = rhi::get_vulkan_native_device(device);
		ASSERT_TRUE(native.has_value());

		const vk::Device vkDevice						   = native.value().device;
		const vk::detail::DispatchLoaderDynamic & dispatch = *native.value().dispatch;
		const owned_image produced						   = make_image(vkDevice, native.value().physicalDevice, dispatch);
		ASSERT_TRUE(static_cast<bool>(produced.image));

		rhi::error error{};
		const rhi::texture_handle adopted = device.adopt_texture<rhi::vulkan_api>(rhi::native_texture<rhi::vulkan_api>{ .image = produced.image },
			{
				.desc			  = shared_texture_desc(),
				.initialOwnership = {
					.op			 = rhi::ownership_op::eAcquire,
					.counterpart = rhi::queue_type::eCompute,
				},
			},
			error);
		ASSERT_TRUE(adopted.is_valid()) << error.message;

		rhi::command_pool pool = device.create_command_pool({ .queueType = rhi::queue_type::eGraphics }, error);
		ASSERT_TRUE(pool.is_valid()) << error.message;
		rhi::command_list list = pool.allocate("azoth.rhi.test.adoptedWrongFamily", error);
		ASSERT_TRUE(list.is_valid()) << error.message;
		ASSERT_TRUE(list.begin(error)) << error.message;

		const azo::array wrong
		{
			rhi::texture_barrier{
				.texture = adopted,
				.before	 = {},
				.after	 = {
					.use	= rhi::resource_use::eCopySrc,
					.stages = rhi::stage::eCopy,
				},
				.ownership = {
					.op			 = rhi::ownership_op::eAcquire,
					.counterpart = rhi::queue_type::eCopy,
				},
			},
		};

		// Ownership is judged at submit. An earlier list in that submit could hand the object over.
		ASSERT_TRUE(list.barriers(rhi::barrier_batch{ .textures = wrong }, error)) << error.message;
		ASSERT_TRUE(list.end(error)) << error.message;

		rhi::queue queue = device.get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(queue.is_valid()) << error.message;
		azo::array<const rhi::command_list *, 1> lists{ &list };
		EXPECT_FALSE(queue.submit(rhi::submit_desc{ .commandLists = lists }, error))
			<< "a barrier acquired the object from a queue it was never declared to be owned by";
		EXPECT_NE(std::string_view(error.message != nullptr ? error.message : "").find("does not hold it"), std::string_view::npos)
			<< "the submit was refused for another reason: " << error.message;
		EXPECT_TRUE(device.destroy(adopted, {}, &error)) << error.message;

		vkDevice.destroyImage(produced.image, nullptr, dispatch);
		vkDevice.freeMemory(produced.memory, nullptr, dispatch);
	}

	namespace
	{
		template <typename Value>
		void expect_forms_agree(const rhi::c_string operation, const bool plainSucceeded, const bool erroredSucceeded, const rhi::error & error,
			const rhi::result<Value> & resulted)
		{
			SCOPED_TRACE(operation);

			EXPECT_EQ(plainSucceeded, erroredSucceeded) << "the form carrying no diagnostic disagreed with the one that does";
			EXPECT_EQ(erroredSucceeded, resulted.has_value()) << "the error form disagreed with the result form";
			EXPECT_EQ(error.code, resulted.has_value() ? rhi::error_code::eOk : resulted.get_error().code) << "the two diagnostic forms named different codes";
		}
	} // namespace

	TEST(VulkanAdoption, EveryTemplatedEntryAgreesAcrossItsForms)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		rhi::error error{};

		expect_forms_agree("device::adopt_buffer",
			device.adopt_buffer<rhi::vulkan_api>(rhi::native_buffer<rhi::vulkan_api>{}, {}).is_valid(),
			device.adopt_buffer<rhi::vulkan_api>(rhi::native_buffer<rhi::vulkan_api>{}, {}, error).is_valid(),
			error,
			device.adopt_buffer_with_result<rhi::vulkan_api>(rhi::native_buffer<rhi::vulkan_api>{}, {}));

		expect_forms_agree("device::adopt_texture",
			device.adopt_texture<rhi::vulkan_api>(rhi::native_texture<rhi::vulkan_api>{}, {}).is_valid(),
			device.adopt_texture<rhi::vulkan_api>(rhi::native_texture<rhi::vulkan_api>{}, {}, error).is_valid(),
			error,
			device.adopt_texture_with_result<rhi::vulkan_api>(rhi::native_texture<rhi::vulkan_api>{}, {}));

		expect_forms_agree("device::adopt_texture_view",
			device.adopt_texture_view<rhi::vulkan_api>(rhi::native_texture_view<rhi::vulkan_api>{}, {}).is_valid(),
			device.adopt_texture_view<rhi::vulkan_api>(rhi::native_texture_view<rhi::vulkan_api>{}, {}, error).is_valid(),
			error,
			device.adopt_texture_view_with_result<rhi::vulkan_api>(rhi::native_texture_view<rhi::vulkan_api>{}, {}));

		expect_forms_agree("device::adopt_sampler",
			device.adopt_sampler<rhi::vulkan_api>(rhi::native_sampler<rhi::vulkan_api>{}, {}).is_valid(),
			device.adopt_sampler<rhi::vulkan_api>(rhi::native_sampler<rhi::vulkan_api>{}, {}, error).is_valid(),
			error,
			device.adopt_sampler_with_result<rhi::vulkan_api>(rhi::native_sampler<rhi::vulkan_api>{}, {}));

		expect_forms_agree("device::adopt_timeline",
			device.adopt_timeline<rhi::vulkan_api>(rhi::native_timeline<rhi::vulkan_api>{}, {}).is_valid(),
			device.adopt_timeline<rhi::vulkan_api>(rhi::native_timeline<rhi::vulkan_api>{}, {}, error).is_valid(),
			error,
			device.adopt_timeline_with_result<rhi::vulkan_api>(rhi::native_timeline<rhi::vulkan_api>{}, {}));

		expect_forms_agree("device::adopt_binary_semaphore",
			device.adopt_binary_semaphore<rhi::vulkan_api>(rhi::native_binary_semaphore<rhi::vulkan_api>{}, {}).is_valid(),
			device.adopt_binary_semaphore<rhi::vulkan_api>(rhi::native_binary_semaphore<rhi::vulkan_api>{}, {}, error).is_valid(),
			error,
			device.adopt_binary_semaphore_with_result<rhi::vulkan_api>(rhi::native_binary_semaphore<rhi::vulkan_api>{}, {}));

		rhi::native_buffer<rhi::vulkan_api> readBackBuffer{};
		expect_forms_agree("device::get_native_buffer",
			device.get_native_buffer<rhi::vulkan_api>(rhi::buffer_handle{}, readBackBuffer),
			device.get_native_buffer<rhi::vulkan_api>(rhi::buffer_handle{}, readBackBuffer, error),
			error,
			device.get_native_buffer_with_result<rhi::vulkan_api>(rhi::buffer_handle{}));

		rhi::native_texture<rhi::vulkan_api> readBackTexture{};
		expect_forms_agree("device::get_native_texture",
			device.get_native_texture<rhi::vulkan_api>(rhi::texture_handle{}, readBackTexture),
			device.get_native_texture<rhi::vulkan_api>(rhi::texture_handle{}, readBackTexture, error),
			error,
			device.get_native_texture_with_result<rhi::vulkan_api>(rhi::texture_handle{}));

		rhi::native_texture_view<rhi::vulkan_api> readBackView{};
		expect_forms_agree("device::get_native_texture_view",
			device.get_native_texture_view<rhi::vulkan_api>(rhi::texture_view_handle{}, readBackView),
			device.get_native_texture_view<rhi::vulkan_api>(rhi::texture_view_handle{}, readBackView, error),
			error,
			device.get_native_texture_view_with_result<rhi::vulkan_api>(rhi::texture_view_handle{}));

		rhi::native_sampler<rhi::vulkan_api> readBackSampler{};
		expect_forms_agree("device::get_native_sampler",
			device.get_native_sampler<rhi::vulkan_api>(rhi::sampler_handle{}, readBackSampler),
			device.get_native_sampler<rhi::vulkan_api>(rhi::sampler_handle{}, readBackSampler, error),
			error,
			device.get_native_sampler_with_result<rhi::vulkan_api>(rhi::sampler_handle{}));

		rhi::native_timeline<rhi::vulkan_api> readBackTimeline{};
		expect_forms_agree("device::get_native_timeline",
			device.get_native_timeline<rhi::vulkan_api>(rhi::timeline_handle{}, readBackTimeline),
			device.get_native_timeline<rhi::vulkan_api>(rhi::timeline_handle{}, readBackTimeline, error),
			error,
			device.get_native_timeline_with_result<rhi::vulkan_api>(rhi::timeline_handle{}));

		rhi::native_binary_semaphore<rhi::vulkan_api> readBackSemaphore{};
		expect_forms_agree("device::get_native_binary_semaphore",
			device.get_native_binary_semaphore<rhi::vulkan_api>(rhi::binary_semaphore_handle{}, readBackSemaphore),
			device.get_native_binary_semaphore<rhi::vulkan_api>(rhi::binary_semaphore_handle{}, readBackSemaphore, error),
			error,
			device.get_native_binary_semaphore_with_result<rhi::vulkan_api>(rhi::binary_semaphore_handle{}));
	}

#endif

#ifdef AZOTH_RHI_TEST_ADOPTION_VULKAN

	TEST(AdoptionCapability, AReportedCapabilityIsOneTheEntriesHonor)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		rhi::error error{};
		const rhi::sampler_handle adopted = device.adopt_sampler<rhi::vulkan_api>(rhi::native_sampler<rhi::vulkan_api>{}, {}, error);
		EXPECT_FALSE(adopted.is_valid());

		if (device.get_caps().supportsResourceAdoption)
		{
			EXPECT_NE(error.code, rhi::error_code::eUnsupportedFeature)
				<< "a device reporting adoption declined the surface as absent, so the block was not published";
		}
		else
		{
			EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature) << "a device reporting no adoption accepted the surface anyway";
		}
	}

	TEST(AdoptionCapability, TheConservativeRasterTierAgreesWithWhatTheDriverAdvertises)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		const rhi::result<rhi::vulkan_native_device> native = rhi::get_vulkan_native_device(device);
		ASSERT_TRUE(native.has_value()) << "a Vulkan device did not hand back its native handles";

		const auto extensions = native.value().physicalDevice.enumerateDeviceExtensionProperties(nullptr, *native.value().dispatch);
		ASSERT_EQ(extensions.result, vk::Result::eSuccess);

		const bool advertised = std::ranges::any_of(extensions.value,
			[](const vk::ExtensionProperties & extension) AZO_NOEXCEPT
			{
				return std::string_view{ extension.extensionName } == VK_EXT_CONSERVATIVE_RASTERIZATION_EXTENSION_NAME;
			});

		const bool reported = device.get_caps().conservativeRasterTier != rhi::conservative_raster_tier::eNone;
		EXPECT_EQ(reported, advertised) << (advertised ? "the driver advertises conservative rasterization and the tier reports none"
													   : "a tier was reported on a driver without the extension");
	}

	TEST(VulkanAdoption, AQueueExposesItsFamilyIndexThroughTheNativePath)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		const rhi::result<rhi::vulkan_native_device> native = rhi::get_vulkan_native_device(device);
		ASSERT_TRUE(native.has_value()) << "a Vulkan device did not hand back its native handles";

		const rhi::result<rhi::native::vulkan_queue_view> view = rhi::get_vulkan_queue_view(device.get_queue(rhi::queue_type::eGraphics));
		ASSERT_TRUE(view.has_value()) << "a Vulkan graphics queue did not hand back a queue view";

		EXPECT_NE(static_cast<VkQueue>(view.value().queue), VK_NULL_HANDLE) << "the queue view carries no queue";
		EXPECT_EQ(view.value().familyIndex, native.value().graphicsQueueFamily)
			<< "the family index on the queue view disagrees with the one the device reports for its graphics queue";
	}

	TEST(VulkanAdoption, ANativeScopeRecordsIntoTheCommandBufferTheAccessorReports)
	{
		expect_a_native_scope_sees_the_backends_own_command_list<rhi::vulkan_api>(
			[](const rhi::native::vulkan_command_list_view & view)
			{
				return view.commandBuffer;
			},
			[](rhi::command_list list)
			{
				return rhi::get_vulkan_command_buffer(list);
			});
	}

	TEST(VulkanRayTracingUsage, RefusesABufferOnlyRayTracingCouldUse)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::vulkan_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine";
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();
		if (device.get_caps().supportsRayTracing)
		{
			GTEST_SKIP() << "this Vulkan device reports ray tracing, so the refusal under test no longer applies";
		}

		for (const rhi::buffer_usage usage :
			{ rhi::buffer_usage::eAccelerationStructureStorage, rhi::buffer_usage::eAccelerationStructureInput, rhi::buffer_usage::eShaderBindingTable })
		{
			rhi::buffer_desc desc{};
			desc.size  = 256;
			desc.usage = usage;

			rhi::error error{};
			EXPECT_FALSE(device.create_buffer(desc, error).is_valid()) << "a ray tracing buffer usage was accepted on a device that declines ray tracing";
			EXPECT_EQ(error.code, rhi::error_code::eUnsupportedFeature);
		}

		rhi::buffer_desc ordinary{};
		ordinary.size  = 256;
		ordinary.usage = rhi::buffer_usage::eStorage;

		rhi::error error{};
		const rhi::buffer_handle buffer = device.create_buffer(ordinary, error);
		EXPECT_TRUE(buffer.is_valid()) << "an ordinary storage buffer was refused";
		if (buffer.is_valid())
		{
			EXPECT_TRUE(device.destroy(buffer, {}, &error));
		}
	}

	[[nodiscard]] rhi::result<rhi::unique_instance> create_configured_vulkan_instance(
		const rhi::native::vulkan_instance_config & config, rhi::graphics_api_id key = rhi::vulkan_api::Id)
	{
		rhi::graphics_api_registry registry;
		if (const auto registered = rhi::register_backend<rhi::vulkan_api>(registry); !registered)
		{
			return registered.get_error();
		}

		const azo::array preferred{ rhi::vulkan_api::Id };
		const azo::array entries
		{
			rhi::instance_config_entry{
				.api	= key,
				.config = &config,
			},
		};
		rhi::instance_desc desc{};
		desc.backendConfigs = entries;

		return rhi::create_instance(registry, preferred, desc);
	}

	TEST_F(vulkan_config_block, StandaloneInstancesReadTheirOwnConfiguration)
	{
		rhi::native::vulkan_instance_config asking{};
		asking.minimumInstanceVersion = rhi::api_version{
			.major = 1,
			.minor = 9,
		};
		const auto refused = create_configured_vulkan_instance(asking);
		ASSERT_FALSE(refused.has_value());
		EXPECT_EQ(refused.get_error().code, rhi::error_code::eUnsupportedFeature);
		const auto unrelated = create_configured_vulkan_instance(asking, rhi::metal_api::Id);
		EXPECT_TRUE(test::ok(unrelated));
	}

	TEST_F(vulkan_config_block, StandaloneInstancesRefuseMissingExtensions)
	{
		static constexpr azo::array<const char * const, 1> noSuchExtension{ "VK_AZO_not_an_extension" };
		rhi::native::vulkan_instance_config asking{};
		asking.instanceExtensions = noSuchExtension;
		const auto refused		  = create_configured_vulkan_instance(asking);
		ASSERT_FALSE(refused.has_value());
		EXPECT_EQ(refused.get_error().code, rhi::error_code::eUnsupportedFeature);
	}

	TEST_F(vulkan_config_block, MalformedInstanceBlocksAreRefused)
	{
		rhi::native::vulkan_instance_config asking{};
		asking.header.byteSize = sizeof(rhi::interface_header);
		const auto shortBlock  = create_configured_vulkan_instance(asking);
		ASSERT_FALSE(shortBlock.has_value());
		EXPECT_EQ(shortBlock.get_error().code, rhi::error_code::eInvalidArgument);
		asking					= {};
		asking.header.version	= 99;
		const auto wrongVersion = create_configured_vulkan_instance(asking);
		ASSERT_FALSE(wrongVersion.has_value());
		EXPECT_EQ(wrongVersion.get_error().code, rhi::error_code::eInvalidArgument);
	}

	TEST_F(vulkan_config_block, InstanceExtensionsAcceptNullAndRepeatedSupportedNames)
	{
		static constexpr azo::array<const char * const, 3> extensions{ nullptr, VK_EXT_DEBUG_UTILS_EXTENSION_NAME, VK_EXT_DEBUG_UTILS_EXTENSION_NAME };
		rhi::native::vulkan_instance_config asking{};
		asking.instanceExtensions = extensions;
		EXPECT_TRUE(test::ok(create_configured_vulkan_instance(asking)));
	}

	TEST_F(vulkan_config_block, DefaultDeviceVersionHonorsTheInstanceTarget)
	{
		rhi::device_builder builder;
		builder.headless().configure_instance<rhi::vulkan_api>(
			[](auto & config)
			{
				config.minimumInstanceVersion = rhi::api_version{
					.major = 1,
					.minor = 2,
				};
			});
		const auto device = builder.build<rhi::vulkan_api>();
		ASSERT_TRUE(test::ok(device));
		EXPECT_EQ(device.value().get().get_caps().apiVersion.major, 1u);
		EXPECT_EQ(device.value().get().get_caps().apiVersion.minor, 2u);
	}

	TEST_F(vulkan_config_block, RegistryBuilderCarriesTheInstanceBlock)
	{
		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(rhi::register_backend<rhi::vulkan_api>(registry)));
		const azo::array preferred{ rhi::vulkan_api::Id };
		rhi::device_builder builder;
		builder.configure_instance<rhi::vulkan_api>(
			[](auto & config)
			{
				config.minimumInstanceVersion = rhi::api_version{
					.major = 1,
					.minor = 9,
				};
			});
		EXPECT_TRUE(test::failed(builder.build(registry, preferred), rhi::error_code::eUnsupportedFeature));
	}

	TEST_F(vulkan_config_block, ADeviceCannotTargetAVersionAboveItsInstance)
	{
		rhi::device_builder builder;
		builder
			.configure_instance<rhi::vulkan_api>(
				[](auto & config)
				{
					config.minimumInstanceVersion = rhi::api_version{
						.major = 1,
						.minor = 2,
					};
				})
			.configure<rhi::vulkan_api>(
				[](auto & config)
				{
					config.deviceVersion = rhi::api_version{
						.major = 1,
						.minor = 3,
					};
				});
		EXPECT_TRUE(test::failed(builder.build<rhi::vulkan_api>(), rhi::error_code::eUnsupportedFeature));
	}

	TEST_F(vulkan_config_block, TheOldDeviceBlockVersionIsRefused)
	{
		rhi::native::vulkan_device_config asking{};
		asking.header.version = 1;
		EXPECT_TRUE(test::failed(create_with<rhi::vulkan_api>(rhi::vulkan_api::Id, asking), rhi::error_code::eInvalidArgument));
	}

	TEST_F(vulkan_config_block, AnInstanceVersionTheLoaderCannotMeetIsRefused)
	{
		rhi::native::vulkan_instance_config asking{};
		asking.minimumInstanceVersion = rhi::api_version{
			.major = 1,
			.minor = 9,
		};
		const azo::array entries
		{
			rhi::instance_config_entry{
				.api	= rhi::vulkan_api::Id,
				.config = &asking,
			},
		};
		rhi::device_desc desc{};
		desc.instanceConfigs = entries;
		const auto refused	 = rhi::create_device<rhi::vulkan_api>(desc);
		ASSERT_FALSE(refused.has_value());
		EXPECT_EQ(refused.get_error().code, rhi::error_code::eUnsupportedFeature);
	}

	TEST_F(vulkan_config_block, AnInstanceExtensionTheLoaderDoesNotAdvertiseIsRefused)
	{
		static constexpr azo::array<const char * const, 1> noSuchExtension{ "VK_AZO_not_an_extension" };
		rhi::native::vulkan_instance_config asking{};
		asking.instanceExtensions = noSuchExtension;
		const azo::array entries
		{
			rhi::instance_config_entry{
				.api	= rhi::vulkan_api::Id,
				.config = &asking,
			},
		};
		rhi::device_desc desc{};
		desc.instanceConfigs = entries;
		const auto refused	 = rhi::create_device<rhi::vulkan_api>(desc);
		ASSERT_FALSE(refused.has_value());
		EXPECT_EQ(refused.get_error().code, rhi::error_code::eUnsupportedFeature);
	}

	TEST_F(vulkan_config_block, ADeviceVersionTheAdapterCannotMeetIsRefused)
	{
		if (const rhi::result<rhi::unique_device> plain = make_device<rhi::vulkan_api>(); !plain.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine: " << test::describe(plain.get_error());
		}

		rhi::native::vulkan_device_config pastTheAdapter{};
		pastTheAdapter.deviceVersion = rhi::api_version{
			.major = 1,
			.minor = 9,
		};

		const rhi::result<rhi::unique_device> refused = create_with<rhi::vulkan_api>(rhi::vulkan_api::Id, pastTheAdapter);
		EXPECT_FALSE(refused.has_value()) << "a device version past what the adapter supports was accepted";
		if (!refused.has_value())
		{
			EXPECT_TRUE(test::error_is_populated(refused.get_error()));
		}

		rhi::native::vulkan_device_config belowTheFloor{};
		belowTheFloor.deviceVersion = rhi::api_version{
			.major = 1,
			.minor = 1,
		};

		const rhi::result<rhi::unique_device> floored = create_with<rhi::vulkan_api>(rhi::vulkan_api::Id, belowTheFloor);
		EXPECT_FALSE(floored.has_value()) << "a device version below the 1.2 floor was accepted";
	}

	TEST_F(vulkan_config_block, ABlockTooShortOrOfAnotherVersionIsRefusedRatherThanDefaulted)
	{
		if (const rhi::result<rhi::unique_device> plain = make_device<rhi::vulkan_api>(); !plain.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine: " << test::describe(plain.get_error());
		}

		rhi::native::vulkan_device_config truncated{};
		truncated.header.byteSize = sizeof(rhi::interface_header);

		const rhi::result<rhi::unique_device> tooShort = create_with<rhi::vulkan_api>(rhi::vulkan_api::Id, truncated);
		EXPECT_FALSE(tooShort.has_value()) << "a block declaring fewer bytes than the backend reads was accepted";
		if (!tooShort.has_value())
		{
			EXPECT_EQ(tooShort.get_error().code, rhi::error_code::eInvalidArgument);
		}

		rhi::native::vulkan_device_config otherVersion{};
		otherVersion.header.version = 99;

		const rhi::result<rhi::unique_device> wrongVersion = create_with<rhi::vulkan_api>(rhi::vulkan_api::Id, otherVersion);
		EXPECT_FALSE(wrongVersion.has_value()) << "a block of a version this backend was not built against was accepted";
		if (!wrongVersion.has_value())
		{
			EXPECT_EQ(wrongVersion.get_error().code, rhi::error_code::eInvalidArgument);
		}
	}

	TEST_F(vulkan_config_block, ADeviceExtensionTheAdapterDoesNotAdvertiseIsRefused)
	{
		if (const rhi::result<rhi::unique_device> plain = make_device<rhi::vulkan_api>(); !plain.has_value())
		{
			GTEST_SKIP() << "no Vulkan device on this machine: " << test::describe(plain.get_error());
		}

		static constexpr azo::array<const char * const, 1> noSuchExtension{ "VK_AZO_not_an_extension" };

		rhi::native::vulkan_device_config asking{};
		asking.deviceExtensions = noSuchExtension;

		const rhi::result<rhi::unique_device> refused = create_with<rhi::vulkan_api>(rhi::vulkan_api::Id, asking);
		EXPECT_FALSE(refused.has_value()) << "an extension no adapter advertises was accepted, so the block's list is being dropped";
		if (!refused.has_value())
		{
			EXPECT_EQ(refused.get_error().code, rhi::error_code::eUnsupportedFeature);
		}
	}

#endif

#ifdef AZOTH_RHI_TEST_ADOPTION_METAL3

	TEST_F(metal_config_block, ComesUpWithNoBlockAtAll)
	{
		const rhi::result<rhi::unique_device> three = make_device<rhi::metal_api>();
		if (!three.has_value() && test::no_adapter_here(three.get_error()))
		{
			GTEST_SKIP() << "no Metal 3 device on this machine: " << test::describe(three.get_error());
		}

		EXPECT_TRUE(three.has_value()) << "a Metal 3 device carrying no configuration block was refused";
	}

	TEST_F(metal_config_block, RefusesABlockPinningItToTheOtherGeneration)
	{
		rhi::native::metal_device_config pinnedToFour{};
		pinnedToFour.generation = rhi::api_version{
			.major = 4,
			.minor = 0,
		};

		const rhi::result<rhi::unique_device> three = create_with<rhi::metal_api>(rhi::metal_api::Id, pinnedToFour);
		EXPECT_FALSE(three.has_value()) << "Metal 3 accepted a block pinning it to a generation it is not";
		if (!three.has_value())
		{
			EXPECT_TRUE(test::error_is_populated(three.get_error()));
		}
	}

	TEST_F(metal_config_block, AGenerationIgnoresABlockKeyedToTheOther)
	{
		rhi::native::metal4_device_config pinnedToThree{};
		pinnedToThree.generation = rhi::api_version{
			.major = 3,
			.minor = 0,
		};

		const rhi::result<rhi::unique_device> three = create_with<rhi::metal_api>(rhi::metal4_api::Id, pinnedToThree);
		EXPECT_TRUE(three.has_value()) << "Metal 3 read a block keyed to Metal 4, so the entry is not matched on its api field";
	}

	TEST_F(metal_config_block, ABlockTooShortOrOfAnotherVersionIsRefusedRatherThanDefaulted)
	{
		rhi::native::metal_device_config truncated{};
		truncated.header.byteSize = sizeof(rhi::interface_header);

		const rhi::result<rhi::unique_device> tooShort = create_with<rhi::metal_api>(rhi::metal_api::Id, truncated);
		EXPECT_FALSE(tooShort.has_value()) << "a block declaring fewer bytes than the backend reads was accepted";
		if (!tooShort.has_value())
		{
			EXPECT_TRUE(test::error_is_populated(tooShort.get_error()));
		}

		rhi::native::metal_device_config otherVersion{};
		otherVersion.header.version = 99;

		const rhi::result<rhi::unique_device> wrongVersion = create_with<rhi::metal_api>(rhi::metal_api::Id, otherVersion);
		EXPECT_FALSE(wrongVersion.has_value()) << "a block of a version this backend was not built against was accepted";
		if (!wrongVersion.has_value())
		{
			EXPECT_TRUE(test::error_is_populated(wrongVersion.get_error()));
		}
	}

	TEST(MetalAdoption, EveryQueueTypeExposesItsCommandQueueThroughTheNativePath)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::metal_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Metal 3 device on this machine: " << test::describe(created.get_error());
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		const rhi::result<rhi::metal_native_device> native = rhi::get_metal_native_device(device);
		ASSERT_TRUE(native.has_value()) << "a Metal 3 device did not hand back its native handles";

		for (const rhi::queue_type type : { rhi::queue_type::eGraphics, rhi::queue_type::eCompute, rhi::queue_type::eCopy })
		{
			const rhi::result<rhi::native::metal_queue_view> view = rhi::get_metal_queue_view(device.get_queue(type));
			ASSERT_TRUE(view.has_value()) << "a Metal 3 queue did not hand back a queue view";
			EXPECT_NE(view.value().queue, nullptr) << "the queue view carries no command queue";

			if (type == rhi::queue_type::eGraphics)
			{
				EXPECT_EQ(view.value().queue, native.value().queue) << "the graphics queue view disagrees with the queue the device reports";
			}
			else
			{
				EXPECT_NE(view.value().queue, native.value().queue) << "a queue of another type answered with the graphics queue";
			}
		}
	}

	TEST(MetalAdoption, APlacedBufferIsHazardTrackedLikeAStandaloneOne)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::metal_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Metal 3 device on this machine: " << test::describe(created.get_error());
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		rhi::error error{};
		const rhi::heap_handle heap = device.create_heap(test::samples::gpu_heap(), error);
		ASSERT_TRUE(test::ok(heap.is_valid(), error));

		rhi::placed_buffer_desc placedDesc{};
		placedDesc.buffer				= test::samples::storage_buffer();
		placedDesc.heap					= heap;
		const rhi::buffer_handle placed = device.create_placed_buffer(placedDesc, error);
		ASSERT_TRUE(test::ok(placed.is_valid(), error));
		const rhi::buffer_handle standalone = device.create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(standalone.is_valid(), error));

		const auto hazardMode = [&](const rhi::buffer_handle buffer)
		{
			rhi::native_buffer<rhi::metal_api> native{};
			EXPECT_TRUE(device.get_native_buffer<rhi::metal_api>(buffer, native, error)) << error.message;
			return native.buffer != nullptr ? native.buffer->hazardTrackingMode() : MTL::HazardTrackingModeDefault;
		};

		EXPECT_EQ(hazardMode(standalone), MTL::HazardTrackingModeTracked)
			<< "a standalone buffer is not hazard tracked, so the comparison below proves nothing";
		EXPECT_EQ(hazardMode(placed), MTL::HazardTrackingModeTracked)
			<< "a placed buffer is untracked, and this backend's barriers encode nothing that would order it";

		EXPECT_TRUE(test::ok(device.destroy(standalone, {}, &error), error));
		EXPECT_TRUE(test::ok(device.destroy(placed, {}, &error), error));
		EXPECT_TRUE(test::ok(device.destroy(heap, {}, &error), error));
	}

	TEST(MetalAdoption, ANativeScopeRecordsIntoTheCommandBufferTheAccessorReports)
	{
		expect_a_native_scope_sees_the_backends_own_command_list<rhi::metal_api>(
			[](const rhi::native::metal_command_list_view & view)
			{
				return view.commandBuffer;
			},
			[](rhi::command_list list)
			{
				return rhi::get_metal_command_buffer(list);
			});
	}

#endif

#ifdef AZOTH_RHI_TEST_ADOPTION_METAL4

	TEST_F(metal4_config_block, ComesUpWithNoBlockAtAll)
	{
		const rhi::result<rhi::unique_device> four = make_device<rhi::metal4_api>();
		if (!four.has_value() && test::no_adapter_here(four.get_error()))
		{
			GTEST_SKIP() << "no Metal 4 device on this machine: " << test::describe(four.get_error());
		}

		EXPECT_TRUE(four.has_value()) << "a Metal 4 device carrying no configuration block was refused";
	}

	TEST_F(metal4_config_block, RefusesABlockPinningItToTheOtherGeneration)
	{
		rhi::native::metal4_device_config pinnedToThree{};
		pinnedToThree.generation = rhi::api_version{
			.major = 3,
			.minor = 0,
		};

		const rhi::result<rhi::unique_device> four = create_with<rhi::metal4_api>(rhi::metal4_api::Id, pinnedToThree);
		EXPECT_FALSE(four.has_value()) << "Metal 4 accepted a block pinning it to a generation it is not";
		if (!four.has_value())
		{
			EXPECT_TRUE(test::error_is_populated(four.get_error()));
		}
	}

	TEST_F(metal4_config_block, AGenerationIgnoresABlockKeyedToTheOther)
	{
		rhi::device_desc plain{};
		plain.validation = rhi::validation_mode::eDeveloper;

		if (rhi::result<rhi::unique_device> unconfigured = make_device<rhi::metal4_api>(); !unconfigured.has_value())
		{
			GTEST_SKIP() << "no Metal 4 device on this machine: " << test::describe(unconfigured.get_error());
		}

		rhi::native::metal_device_config pinnedToThree{};
		pinnedToThree.generation = rhi::api_version{
			.major = 3,
			.minor = 0,
		};

		const rhi::result<rhi::unique_device> four = create_with<rhi::metal4_api>(rhi::metal_api::Id, pinnedToThree);
		EXPECT_TRUE(four.has_value()) << "Metal 4 read a block keyed to Metal 3, so the entry is not matched on its api field";
	}

	TEST_F(metal4_config_block, ABlockTooShortOrOfAnotherVersionIsRefusedRatherThanDefaulted)
	{
		rhi::native::metal4_device_config truncated{};
		truncated.header.byteSize = sizeof(rhi::interface_header);

		const rhi::result<rhi::unique_device> tooShort = create_with<rhi::metal4_api>(rhi::metal4_api::Id, truncated);
		EXPECT_FALSE(tooShort.has_value()) << "a block declaring fewer bytes than the backend reads was accepted";
		if (!tooShort.has_value())
		{
			EXPECT_TRUE(test::error_is_populated(tooShort.get_error()));
		}

		rhi::native::metal4_device_config otherVersion{};
		otherVersion.header.version = 99;

		const rhi::result<rhi::unique_device> wrongVersion = create_with<rhi::metal4_api>(rhi::metal4_api::Id, otherVersion);
		EXPECT_FALSE(wrongVersion.has_value()) << "a block of a version this backend was not built against was accepted";
		if (!wrongVersion.has_value())
		{
			EXPECT_TRUE(test::error_is_populated(wrongVersion.get_error()));
		}
	}

	TEST(Metal4Adoption, EveryQueueTypeExposesItsCommandQueueThroughTheNativePath)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::metal4_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no Metal 4 device on this machine: " << test::describe(created.get_error());
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		const rhi::result<rhi::metal4_native_device> native = rhi::get_metal4_native_device(device);
		ASSERT_TRUE(native.has_value()) << "a Metal 4 device did not hand back its native handles";

		for (const rhi::queue_type type : { rhi::queue_type::eGraphics, rhi::queue_type::eCompute, rhi::queue_type::eCopy })
		{
			const rhi::result<rhi::native::metal4_queue_view> view = rhi::get_metal4_queue_view(device.get_queue(type));
			ASSERT_TRUE(view.has_value()) << "a Metal 4 queue did not hand back a queue view";
			EXPECT_NE(view.value().queue, nullptr) << "the queue view carries no command queue";

			if (type == rhi::queue_type::eGraphics)
			{
				EXPECT_EQ(view.value().queue, native.value().queue) << "the graphics queue view disagrees with the queue the device reports";
			}
			else
			{
				EXPECT_NE(view.value().queue, native.value().queue) << "a queue of another type answered with the graphics queue";
			}
		}
	}

	TEST(Metal4Adoption, ANativeScopeRecordsIntoTheCommandBufferTheAccessorReports)
	{
		expect_a_native_scope_sees_the_backends_own_command_list<rhi::metal4_api>(
			[](const rhi::native::metal4_command_list_view & view)
			{
				return view.commandBuffer;
			},
			[](rhi::command_list list)
			{
				return rhi::get_metal4_command_buffer(list);
			});
	}

#endif

#ifdef AZOTH_RHI_TEST_ADOPTION_D3D12

	TEST(D3D12Adoption, EveryQueueTypeExposesItsCommandQueueThroughTheNativePath)
	{
		rhi::result<rhi::unique_device> created = make_device<rhi::d3d12_api>();
		if (!created.has_value())
		{
			GTEST_SKIP() << "no D3D12 device on this machine: " << test::describe(created.get_error());
		}

		rhi::unique_device owned = std::move(created).value();
		rhi::device device		 = owned.get();

		const rhi::result<rhi::d3d12_native_device> native = rhi::get_d3d12_native_device(device);
		ASSERT_TRUE(native.has_value()) << "a D3D12 device did not hand back its native handles";

		const azo::array expected{ std::pair{ rhi::queue_type::eGraphics, native.value().graphicsQueue },
			std::pair{ rhi::queue_type::eCompute, native.value().computeQueue },
			std::pair{ rhi::queue_type::eCopy, native.value().copyQueue } };

		for (const auto [type, reported] : expected)
		{
			const rhi::result<rhi::native::d3d12_queue_view> view = rhi::get_d3d12_queue_view(device.get_queue(type));
			ASSERT_TRUE(view.has_value()) << "a D3D12 queue did not hand back a queue view";
			EXPECT_NE(view.value().queue, nullptr) << "the queue view carries no command queue";
			EXPECT_EQ(view.value().queue, reported) << "the queue view disagrees with the queue the device reports for this type";
		}
	}

	TEST(D3D12Adoption, ANativeScopeRecordsIntoTheCommandListTheAccessorReports)
	{
		expect_a_native_scope_sees_the_backends_own_command_list<rhi::d3d12_api>(
			[](const rhi::native::d3d12_command_list_view & view)
			{
				return view.commandList;
			},
			[](rhi::command_list list)
			{
				return rhi::get_d3d12_command_list(list);
			});
	}

#endif

} // namespace
