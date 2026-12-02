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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/external.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class external_test : public test::backend_test
	{
	protected:
		void SetUp() override
		{
			test::backend_test::SetUp();

			if (testing::Test::IsSkipped())
			{
				return;
			}

			rhi::instance_desc desc{};
			desc.applicationName = "external_test";
			desc.validation		 = rhi::validation_mode::eOff;

			const azo::array only{ current_backend().id };
			rhi::result<rhi::unique_instance> created = rhi::create_instance(harness().registry(), only, desc);
			ASSERT_TRUE(test::ok(created)) << "the backend under test could not make an instance to ask";
			m_instance = std::move(created).value();
		}

		[[nodiscard]] rhi::instance inst() const AZO_NOEXCEPT
		{
			return m_instance.get();
		}

	private:
		rhi::unique_instance m_instance;
	};

	AZO_RHI_BACKEND_SUITE(external_test);

	constexpr auto AllHandleTypes = rhi::AllExternalHandleTypes;

	constexpr azo::array AllKinds
	{
		rhi::external_object_kind::eBuffer,
		rhi::external_object_kind::eTexture,
		rhi::external_object_kind::eTimeline,
		rhi::external_object_kind::eBinarySemaphore,
		rhi::external_object_kind::eHeap,
	};

	TEST_P(external_test, AnswersEveryKindAndHandleTypeWithoutFailing)
	{
		for (const rhi::external_object_kind kind : AllKinds)
		{
			for (const rhi::external_handle_type handleType : AllHandleTypes)
			{
				const rhi::external_handle_support_desc desc
				{
					.adapterIndex = 0,
					.kind		  = kind,
					.handleType	  = handleType,
					.format		  = rhi::format::eRGBA8UNorm,
				};

				rhi::error error{};
				rhi::external_handle_support support{};

				EXPECT_TRUE(test::ok(inst().query_external_handle_support(desc, support, error), error))
					<< "the query failed without answering no for kind " << static_cast<int>(std::to_underlying(kind)) << " and handle type "
					<< std::to_underlying(handleType);
			}
		}
	}

	TEST_P(external_test, RefusesAnAdapterIndexTheInstanceDoesNotHave)
	{
		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "a backend that publishes an external capability block");

		const rhi::external_handle_support_desc desc
		{
			.adapterIndex = 4096,
			.kind		  = rhi::external_object_kind::eBuffer,
			.handleType	  = rhi::external_handle_type::eOpaqueFd,
		};

		rhi::error error{};
		rhi::external_handle_support support{};

		EXPECT_FALSE(inst().query_external_handle_support(desc, support, error)) << "the query answered about an adapter that does not exist";
		EXPECT_TRUE(test::error_is_populated(error));
		EXPECT_FALSE(support.exportable) << "a refused query left a result behind";
		EXPECT_FALSE(support.importable);
	}

	TEST_P(external_test, NeverReportsABufferSharedThroughASynchronizationOnlyHandle)
	{
		for (const rhi::external_handle_type handleType : { rhi::external_handle_type::eD3D12Fence, rhi::external_handle_type::eMtlSharedEvent })
		{
			const rhi::external_handle_support_desc desc
			{
				.adapterIndex = 0,
				.kind		  = rhi::external_object_kind::eBuffer,
				.handleType	  = handleType,
			};

			rhi::error error{};
			rhi::external_handle_support support{};
			ASSERT_TRUE(test::ok(inst().query_external_handle_support(desc, support, error), error));

			EXPECT_FALSE(support.exportable) << "a buffer was reported exportable through a synchronization-only handle type";
			EXPECT_FALSE(support.importable) << "a buffer was reported importable through a synchronization-only handle type";
		}
	}

	TEST_P(external_test, NeverReportsASemaphoreSharedThroughAMemoryOnlyHandle)
	{
		for (const rhi::external_object_kind kind : { rhi::external_object_kind::eTimeline, rhi::external_object_kind::eBinarySemaphore })
		{
			for (const rhi::external_handle_type handleType :
				{ rhi::external_handle_type::eDmaBuf, rhi::external_handle_type::eMtlSharedTexture, rhi::external_handle_type::eD3D12Heap })
			{
				const rhi::external_handle_support_desc desc
				{
					.adapterIndex = 0,
					.kind		  = kind,
					.handleType	  = handleType,
				};

				rhi::error error{};
				rhi::external_handle_support support{};
				ASSERT_TRUE(test::ok(inst().query_external_handle_support(desc, support, error), error));

				EXPECT_FALSE(support.exportable) << "a semaphore was reported exportable through a memory-only handle type";
				EXPECT_FALSE(support.importable) << "a semaphore was reported importable through a memory-only handle type";
			}
		}
	}

	TEST_P(external_test, ASupportedHandleTypeIsCompatibleWithItself)
	{
		bool anySupported = false;

		for (const rhi::external_object_kind kind : AllKinds)
		{
			for (const rhi::external_handle_type handleType : AllHandleTypes)
			{
				const rhi::external_handle_support_desc desc
				{
					.adapterIndex = 0,
					.kind		  = kind,
					.handleType	  = handleType,
					.format		  = rhi::format::eRGBA8UNorm,
				};

				rhi::error error{};
				rhi::external_handle_support support{};
				ASSERT_TRUE(test::ok(inst().query_external_handle_support(desc, support, error), error));

				if (!support.exportable && !support.importable)
				{
					continue;
				}

				anySupported = true;
				EXPECT_TRUE(support.compatibleTypes.contains(handleType))
					<< "a supported handle type is absent from its own compatible mask, so nothing could be paired with it";
			}
		}

		if (!anySupported)
		{
			GTEST_SKIP() << "this adapter reports no external sharing through any handle type the RHI names, so there was no mask to check here";
		}
	}

	TEST_P(external_test, AsksTimelineAndBinarySemaphoresSeparately)
	{
		bool anyDifference = false;

		for (const rhi::external_handle_type handleType : AllHandleTypes)
		{
			rhi::error error{};
			rhi::external_handle_support timeline{};
			rhi::external_handle_support binary{};

			ASSERT_TRUE(test::ok(inst().query_external_handle_support(
									 {
										 .adapterIndex = 0,
										 .kind		   = rhi::external_object_kind::eTimeline,
										 .handleType   = handleType,
									 },
									 timeline,
									 error),
				error));
			ASSERT_TRUE(test::ok(inst().query_external_handle_support(
									 {
										 .adapterIndex = 0,
										 .kind		   = rhi::external_object_kind::eBinarySemaphore,
										 .handleType   = handleType,
									 },
									 binary,
									 error),
				error));

			if (timeline.exportable != binary.exportable || timeline.importable != binary.importable)
			{
				anyDifference = true;
			}
		}

		if (!anyDifference)
		{
			GTEST_SKIP() << "no handle type distinguishes timeline from binary semaphores";
		}
	}

	TEST_P(external_test, CreatesExactlyTheExportableResourcesTheQueryReports)
	{
		bool sawAccepted = false;
		bool sawRefused	 = false;

		for (const rhi::external_handle_type handleType : AllHandleTypes)
		{
			rhi::error queryError{};
			rhi::external_handle_support support{};
			ASSERT_TRUE(test::ok(inst().query_external_handle_support(
									 {
										 .adapterIndex = 0,
										 .kind		   = rhi::external_object_kind::eBuffer,
										 .handleType   = handleType,
									 },
									 support,
									 queryError),
				queryError));

			rhi::buffer_desc desc	   = test::samples::storage_buffer();
			desc.exportableHandleTypes = handleType;

			rhi::error createError{};
			const rhi::buffer_handle buffer = dev().create_buffer(desc, createError);

			if (support.exportable)
			{
				sawAccepted = true;
				EXPECT_TRUE(test::ok(buffer.is_valid(), createError))
					<< "a device reporting this handle type exportable refused to create a buffer declaring it";
				if (buffer.is_valid())
				{
					rhi::error destroyError{};
					EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &destroyError), destroyError));
				}
			}
			else
			{
				sawRefused = true;
				EXPECT_FALSE(buffer.is_valid()) << "a device reporting this handle type not exportable created a buffer declaring it anyway";
				EXPECT_TRUE(test::error_is_populated(createError));
			}
		}

		EXPECT_TRUE(sawRefused) << "no handle type was refused, so the refusal side of this case proved nothing";

		if (!sawAccepted)
		{
			RecordProperty("acceptingHalf", "not run, this adapter exports no buffer handle type");
		}
	}

	TEST_P(external_test, CreatesAnOrdinaryResourceWhenNothingIsDeclared)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error)) << "declaring no external handle types changed ordinary buffer creation";
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(external_test, CreatesExactlyTheExportableHeapsTheQueryReports)
	{
		bool sawRefused = false;

		for (const rhi::external_handle_type handleType : AllHandleTypes)
		{
			rhi::error queryError{};
			rhi::external_handle_support support{};
			ASSERT_TRUE(test::ok(inst().query_external_handle_support(
									 {
										 .adapterIndex = 0,
										 .kind		   = rhi::external_object_kind::eHeap,
										 .handleType   = handleType,
									 },
									 support,
									 queryError),
				queryError));

			rhi::heap_desc desc		   = test::samples::gpu_heap(std::uint64_t{ 64 } * 1024);
			desc.exportableHandleTypes = handleType;

			rhi::error createError{};
			const rhi::heap_handle heap = dev().create_heap(desc, createError);

			if (support.exportable)
			{
				EXPECT_TRUE(test::ok(heap.is_valid(), createError)) << "a device reporting this heap handle type exportable refused to create one";
				if (heap.is_valid())
				{
					rhi::error destroyError{};
					EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &destroyError), destroyError));
				}
			}
			else
			{
				sawRefused = true;
				EXPECT_FALSE(heap.is_valid()) << "a device reporting this heap handle type not exportable created one declaring it anyway";
				EXPECT_TRUE(test::error_is_populated(createError));
			}
		}

		EXPECT_TRUE(sawRefused) << "no heap handle type was refused, so the refusal side of this case proved nothing";
	}

	TEST_P(external_test, NeverReportsASemaphoreSharedThroughAHeapHandle)
	{
		for (const rhi::external_object_kind kind : { rhi::external_object_kind::eTimeline, rhi::external_object_kind::eBinarySemaphore })
		{
			rhi::error error{};
			rhi::external_handle_support support{};
			ASSERT_TRUE(test::ok(inst().query_external_handle_support(
									 {
										 .adapterIndex = 0,
										 .kind		   = kind,
										 .handleType   = rhi::external_handle_type::eD3D12Heap,
									 },
									 support,
									 error),
				error));

			EXPECT_FALSE(support.exportable) << "a semaphore was reported exportable through a heap handle type";
			EXPECT_FALSE(support.importable) << "a semaphore was reported importable through a heap handle type";
		}
	}

} // namespace
