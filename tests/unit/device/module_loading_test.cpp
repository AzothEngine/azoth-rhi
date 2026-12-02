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
#include "azoth/core/debug/assert.hpp"
#include "azoth/rhi/backend/device_tag.hpp"
#include "azoth/rhi/core/build_config.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/rhi/module/abi_stamp.hpp"
#include "azoth/rhi/module/backend_module.hpp"
#include "azoth/rhi/module/entry_point.hpp"
#include "azoth/rhi/resources/binding_abi.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"

#include <gtest/gtest.h>

#ifdef _WIN32
	#ifndef WIN32_LEAN_AND_MEAN
		#define WIN32_LEAN_AND_MEAN
	#endif
	#include "azoth/core/platform/win32/windows.hpp"
#else
	#include <dlfcn.h>
#endif

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint> // NOLINT
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	constexpr std::string_view LoadableBackend = "studio.rhi.loadable";
	constexpr const char * ModulePath		   = AZOTH_RHI_TEST_LOADABLE_MODULE_PATH;
	constexpr const char * UnversionedPath	   = AZOTH_RHI_TEST_UNVERSIONED_MODULE_PATH;
	constexpr const char * UnstampedPath	   = AZOTH_RHI_TEST_UNSTAMPED_MODULE_PATH;

	[[nodiscard]] bool message_has(const rhi::error & error, const std::string_view text)
	{
		return error.message != nullptr && std::string_view{ error.message }.find(text) != std::string_view::npos;
	}

	// Opens the image directly to call the entry point with arguments the host never passes.
	class opened_image final
	{
	public:
		explicit opened_image(const char * path) AZO_NOEXCEPT
		{
#ifdef _WIN32
			m_handle = static_cast<void *>(::LoadLibraryA(path));
#else
			m_handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
		}

		~opened_image()
		{
			if (m_handle == nullptr)
			{
				return;
			}
#ifdef _WIN32
			AZO_DISCARD(::FreeLibrary(static_cast<HMODULE>(m_handle)));
#else
			AZO_DISCARD(dlclose(m_handle));
#endif
		}

		opened_image(const opened_image &)			   = delete;
		opened_image & operator=(const opened_image &) = delete;

		[[nodiscard]] rhi::module_entry_point entry() const AZO_NOEXCEPT
		{
#ifdef _WIN32
			const FARPROC symbol = ::GetProcAddress(static_cast<HMODULE>(m_handle), rhi::ModuleEntryPointName);
#else
			void * const symbol = dlsym(m_handle, rhi::ModuleEntryPointName);
#endif
			// NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the loader returns an untyped symbol.
			return reinterpret_cast<rhi::module_entry_point>(symbol);
		}

	private:
		void * m_handle = nullptr;
	};

	[[nodiscard]] bool order_contains(const rhi::backend_selection & backends, const std::string_view canonicalName)
	{
		const std::span<const rhi::backend_info> order = backends.preferred();

		return std::ranges::any_of(order,
			[canonicalName](const rhi::backend_info & info)
			{
				return info.canonicalName == canonicalName;
			});
	}

	TEST(ModuleLoading, LoadsAndDescribesItself)
	{
		rhi::result<rhi::backend_module> loaded = rhi::backend_module::load(ModulePath);
		ASSERT_TRUE(test::ok(loaded)) << "the module at " << ModulePath << " did not load";

		EXPECT_TRUE(loaded.value().is_loaded());
		ASSERT_EQ(loaded.value().entries().size(), 1u);
		EXPECT_EQ(loaded.value().entries().front().canonicalName, LoadableBackend);
		EXPECT_EQ(loaded.value().live_objects(), 0u);

		EXPECT_TRUE(test::ok(loaded.value().unload()));
		EXPECT_FALSE(loaded.value().is_loaded());
	}

	TEST(ModuleLoading, NamesTheModuleOwnsOutliveTheEntryPointCall)
	{
		rhi::result<rhi::backend_module> loaded = rhi::backend_module::load(ModulePath);
		ASSERT_TRUE(test::ok(loaded));

		const rhi::backend_entry & entry = loaded.value().entries().front();
		EXPECT_EQ(entry.canonicalName, LoadableBackend);
		EXPECT_FALSE(entry.displayName.empty());

		const char * inside = entry.canonicalName.data();
		EXPECT_TRUE(test::ok(loaded.value().unload()));
		EXPECT_NE(inside, nullptr) << "the module reported no name pointer";
	}

	TEST(ModuleLoading, NameViewsSurviveMoveConstructionAndAssignment)
	{
		rhi::backend_module surviving;
		const char * canonicalAddress = nullptr;
		const char * displayAddress	  = nullptr;
		std::string displayName;
		{
			rhi::result<rhi::backend_module> loaded = rhi::backend_module::load(ModulePath);
			ASSERT_TRUE(test::ok(loaded));
			ASSERT_EQ(loaded.value().entries().size(), 1u);
			const rhi::backend_entry & entry = loaded.value().entries().front();
			canonicalAddress				 = entry.canonicalName.data();
			displayAddress					 = entry.displayName.data();
			displayName						 = entry.displayName;

			rhi::backend_module moved = std::move(loaded).value();
			surviving				  = std::move(moved);
		}

		ASSERT_EQ(surviving.entries().size(), 1u);
		const rhi::backend_entry & entry = surviving.entries().front();
		EXPECT_EQ(entry.canonicalName, LoadableBackend);
		EXPECT_EQ(entry.canonicalName.data(), canonicalAddress);
		EXPECT_EQ(entry.displayName, displayName);
		EXPECT_EQ(entry.displayName.data(), displayAddress);
		EXPECT_TRUE(test::ok(surviving.unload()));
	}

	TEST(ModuleLoading, ModuleReachesTheHostState)
	{
		rhi::result<rhi::backend_module> loaded = rhi::backend_module::load(ModulePath);
		ASSERT_TRUE(test::ok(loaded));

		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested		  = "loadable",
				.includeAvailable = false,
			},
		};
		ASSERT_TRUE(test::ok(backends.add_module(loaded.value().entries())));

		std::uint32_t held = 0;
		ASSERT_TRUE(rhi::detail_rhi::acquire_device_tag(held));
		{
			const rhi::result<rhi::unique_instance> instance = backends.create_instance();
			ASSERT_TRUE(test::ok(instance)) << "the module's backend did not register through the host";

			azo::array<rhi::adapter_info, 1> adapters{};
			std::uint32_t count = 0;
			ASSERT_TRUE(instance.value().get().enumerate_adapters(adapters, count));
			ASSERT_EQ(count, 1u);

			const rhi::adapter_info & reported = adapters.front();
			EXPECT_NE(reported.deviceId, 0u);
			EXPECT_NE(reported.deviceId, held) << "the module handed out a tag the host holds, so it has its own tag pool";
			EXPECT_EQ(reported.vendorId, std::to_underlying(rhi::get_clip_space()));
			EXPECT_EQ(reported.dedicatedSystemMemoryBytes, std::bit_cast<std::uintptr_t>(&rhi::detail_rhi::profiler_slot()))
				<< "the module reads a profiler slot other than the host's";
			EXPECT_EQ(reported.sharedSystemMemoryBytes, static_cast<std::uint64_t>(std::to_underlying(rhi::error_code::eValidationFailed)))
				<< "resolving device blocks through the host did not run the host's validation";

			const rhi::shader_binding_disagreement expected = rhi::check_shader_binding_map(
				rhi::make_graphics_api_id(LoadableBackend), rhi::binding_tier{}, rhi::shader_abi_layout{}, rhi::shader_binding_map{});
			EXPECT_EQ(reported.unifiedMemoryArchitecture, expected.wrongAbiVersion);
			EXPECT_EQ(reported.linkedAdapter, expected.found);
			EXPECT_TRUE(reported.unifiedMemoryArchitecture) << "an empty binding map should fail on its ABI version, so this compares nothing";
		}

		rhi::detail_rhi::release_device_tag(held);

		EXPECT_TRUE(test::ok(loaded.value().unload()));
	}

	struct reported_assert final
	{
		int count					 = 0;
		azo::debug::assert_type kind = azo::debug::assert_type::ePanic;
		std::string expression;
		std::string file;
		std::string message;
	};

	reported_assert g_Reported{};

	void record_assert(const azo::debug::assertion_info & info)
	{
		++g_Reported.count;
		g_Reported.kind		  = info.type;
		g_Reported.expression = info.expression_string;
		g_Reported.file		  = info.file_name;
		g_Reported.message	  = info.message.value_or("");
	}

	TEST(ModuleLoading, ModuleAssertReachesTheHostHandler)
	{
		rhi::result<rhi::backend_module> loaded = rhi::backend_module::load(ModulePath);
		ASSERT_TRUE(test::ok(loaded));

		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested		  = "loadable",
				.includeAvailable = false,
			},
		};
		ASSERT_TRUE(test::ok(backends.add_module(loaded.value().entries())));

		g_Reported							   = reported_assert{};
		const azo::debug::handler_ptr previous = azo::debug::get_failure_handler();
		azo::debug::set_failure_handler(&record_assert);

		{
			const rhi::result<rhi::unique_instance> instance = backends.create_instance();
			ASSERT_TRUE(test::ok(instance));

			azo::array<rhi::adapter_info, 2> adapters{};
			std::uint32_t count = 0;
			AZO_DISCARD(instance.value().get().enumerate_adapters(adapters, count));
		}

		azo::debug::set_failure_handler(previous);

		EXPECT_EQ(g_Reported.count, 1) << "the module's failed assert never reached the host's failure handler";
		EXPECT_EQ(g_Reported.kind, azo::debug::assert_type::eAssertion) << "AZO_ENFORCE arrived as another kind of failure";
		EXPECT_NE(g_Reported.expression.find("adapters.size() <= 1"), std::string::npos) << g_Reported.expression;
		EXPECT_TRUE(g_Reported.file.ends_with("loadable_backend.cpp")) << g_Reported.file;
		EXPECT_EQ(g_Reported.message, "the loadable backend reports one adapter");

		EXPECT_TRUE(test::ok(loaded.value().unload()));
	}

	TEST(ModuleLoading, AnUnversionedEntryIsRefusedWithoutBeingCalled)
	{
		// The fixture's azoRhiDescribeModule aborts. A host that called it would not reach the checks below.
		const rhi::result<rhi::backend_module> refused = rhi::backend_module::load(UnversionedPath);
		ASSERT_FALSE(refused.has_value()) << "a module ABI 2 entry point was accepted";
		const rhi::error & error = refused.get_error();
		EXPECT_EQ(error.code, rhi::error_code::eIncompatibleAbi);
		EXPECT_TRUE(message_has(error, "older module ABI")) << error.message;
		EXPECT_TRUE(message_has(error, "module ABI 2")) << error.message;
		EXPECT_TRUE(message_has(error, "module ABI " AZO_RHI_MODULE_ABI_VERSION_STRING)) << error.message;
		EXPECT_TRUE(message_has(error, rhi::ModuleEntryPointName)) << error.message;
	}

	TEST(ModuleLoading, AModuleThatNeverStampsIsRefused)
	{
		const rhi::result<rhi::backend_module> refused = rhi::backend_module::load(UnstampedPath);
		ASSERT_FALSE(refused.has_value()) << "a module that wrote no ABI stamp passed the stamp check";
		EXPECT_EQ(refused.get_error().code, rhi::error_code::eIncompatibleAbi);
		EXPECT_TRUE(message_has(refused.get_error(), "without writing its ABI stamp")) << refused.get_error().message;
	}

	TEST(ModuleLoading, TheEntryRefusesAMissingOrSmallerHostTable)
	{
		const opened_image image{ ModulePath };
		const rhi::module_entry_point entry = image.entry();
		ASSERT_NE(entry, nullptr) << "the module does not export " << rhi::ModuleEntryPointName;

		// The host clears the version before the call. Only an entry that stamps can make the stamps equal.
		rhi::module_description noHost{};
		noHost.stamp.moduleAbiVersion = 0;
		EXPECT_FALSE(entry(nullptr, &noHost)) << "the entry accepted no host table";
		EXPECT_EQ(noHost.stamp, rhi::current_abi_stamp()) << "the entry did not stamp before refusing, so a host could not tell why";

		const opened_image unstamped{ UnstampedPath };
		const rhi::module_entry_point silent = unstamped.entry();
		ASSERT_NE(silent, nullptr);

		rhi::module_description silentHost{};
		silentHost.stamp.moduleAbiVersion = 0;
		EXPECT_FALSE(silent(nullptr, &silentHost));
		EXPECT_NE(silentHost.stamp, rhi::current_abi_stamp()) << "an entry that never stamps passed the stamp comparison above";

		rhi::module_host smaller{};
		smaller.byteSize = sizeof(rhi::module_host) - 1;
		rhi::module_description smallHost{};
		EXPECT_FALSE(entry(&smaller, &smallHost)) << "the entry accepted a host table smaller than the one it was built against";

		const rhi::module_host whole{};
		EXPECT_FALSE(entry(&whole, nullptr)) << "the entry accepted nowhere to write its description";
	}

	TEST(ModuleLoading, ModuleAbiStamp)
	{
		const rhi::abi_stamp mine = rhi::current_abi_stamp();
		EXPECT_EQ(mine, rhi::current_abi_stamp()) << "the stamp is not stable within one build, so it can compare nothing";

		rhi::abi_stamp differentLibrary	 = mine;
		differentLibrary.standardLibrary = mine.standardLibrary + 1;
		EXPECT_FALSE(differentLibrary == mine) << "a different standard library was accepted";

		rhi::abi_stamp differentWidth = mine;
		differentWidth.pointerBits	  = mine.pointerBits == 64 ? 32 : 64;
		EXPECT_FALSE(differentWidth == mine);

		rhi::abi_stamp differentLanguage = mine;
		differentLanguage.languageValue	 = mine.languageValue + 1;
		EXPECT_FALSE(differentLanguage == mine);

		EXPECT_EQ((mine.languageValue >> 62U) & 1U, AZOTH_CONFIG_DISABLE_NOEXCEPT ? 1U : 0U)
			<< "the stamp does not record whether boundary functions are noexcept, so a module built the other way would be called";

		rhi::abi_stamp otherNoexcept = mine;
		otherNoexcept.languageValue ^= 1ULL << 62U;
		EXPECT_FALSE(otherNoexcept == mine);

		rhi::abi_stamp differentAbi	  = mine;
		differentAbi.moduleAbiVersion = mine.moduleAbiVersion + 1;
		EXPECT_FALSE(differentAbi == mine);

		rhi::abi_stamp differentRhi	 = mine;
		differentRhi.rhiVersionMajor = mine.rhiVersionMajor + 1;
		EXPECT_FALSE(differentRhi == mine);

		const rhi::result<rhi::backend_module> notAModule = rhi::backend_module::load("azoth.rhi.test.nothing-is-here");
		EXPECT_FALSE(notAModule.has_value());
		EXPECT_TRUE(test::error_is_populated(notAModule.get_error()));
	}

	TEST(ModuleLoading, ModuleUnloadRefusedWhileLive)
	{
		rhi::result<rhi::backend_module> loaded = rhi::backend_module::load(ModulePath);
		ASSERT_TRUE(test::ok(loaded));

		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested		  = "loadable",
				.includeAvailable = false,
			},
		};
		ASSERT_TRUE(test::ok(backends.add_module(loaded.value().entries())));
		ASSERT_TRUE(order_contains(backends, LoadableBackend)) << "the module's backend did not join the order";

		{
			const rhi::result<rhi::unique_instance> instance = backends.create_instance();
			ASSERT_TRUE(test::ok(instance)) << "the loaded backend could not bring up an instance";
			ASSERT_EQ(loaded.value().live_objects(), 1u) << "the module did not count what it handed out";

			const rhi::result<void> refused = loaded.value().unload();
			EXPECT_TRUE(test::failed(refused, rhi::error_code::eInvalidState)) << "the module unloaded with a live object through it";
			EXPECT_TRUE(loaded.value().is_loaded()) << "a refused unload still closed the image";
		}

		EXPECT_EQ(loaded.value().live_objects(), 0u);
		EXPECT_TRUE(test::ok(loaded.value().unload()));
		EXPECT_FALSE(loaded.value().is_loaded());
	}

	TEST(ModuleLoading, NoDanglingAfterUnload)
	{
		{
			rhi::result<rhi::backend_module> loaded = rhi::backend_module::load(ModulePath);
			ASSERT_TRUE(test::ok(loaded));

			rhi::backend_selection backends{ rhi::backend_preference{ .includeAvailable = false } };
			ASSERT_TRUE(test::ok(backends.add_module(loaded.value().entries())));

			EXPECT_TRUE(test::ok(loaded.value().unload()));
			EXPECT_EQ(loaded.value().entries().size(), 0u) << "the entries survived the unload that invalidated them";
		}

		rhi::backend_selection after{ rhi::backend_preference{ .includeAvailable = false } };
		ASSERT_TRUE(test::ok(after.add_catalog()));
		EXPECT_FALSE(order_contains(after, LoadableBackend)) << "an unloaded module's backend is still reachable by name";
	}

	TEST(ModuleLoading, ConcurrentModuleLoad)
	{
		constexpr int threads = 4;

		std::atomic<int> loadedCount{ 0 };
		std::atomic<int> unloadedCount{ 0 };
		azo::vector<std::thread> workers;
		workers.reserve(threads);

		for (int worker = 0; worker < threads; ++worker)
		{
			workers.emplace_back(
				[&]
				{
					rhi::result<rhi::backend_module> loaded = rhi::backend_module::load(ModulePath);
					if (!loaded)
					{
						return;
					}

					loadedCount.fetch_add(1, std::memory_order_relaxed);
					if (loaded.value().unload())
					{
						unloadedCount.fetch_add(1, std::memory_order_relaxed);
					}
				});
		}

		for (std::thread & worker : workers)
		{
			worker.join();
		}

		EXPECT_EQ(loadedCount.load(), threads) << "a concurrent load was lost";
		EXPECT_EQ(unloadedCount.load(), threads) << "a concurrent unload was refused or lost";
	}

} // namespace
