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
#include "azoth/core/stl/hash.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/core/hash.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest-spi.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint> // NOLINT
#include <functional>
#include <iterator>
#include <span>
#include <string_view>
#include <thread>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	[[nodiscard]] std::string_view name_of(const rhi::backend_info & info)
	{
		return rhi::short_api_name(info.canonicalName);
	}

	namespace custom
	{

		struct studio_api final : rhi::graphics_api_tag_root
		{
			static constexpr std::string_view CanonicalName = "studio.rhi.custom";
			static constexpr std::string_view DisplayName	= "Studio Custom";
			static constexpr rhi::graphics_api_id Id		= rhi::make_graphics_api_id(CanonicalName);
		};

		static_assert(rhi::graphics_api_tag<studio_api>);

		struct instance final
		{
			const rhi::backend_object * object = nullptr;
		};

		inline rhi::instance_api g_Table{};
		inline instance g_Instance{};

		[[nodiscard]] const void * query_interface(void * /*object*/, const rhi::interface_id id, const std::uint32_t minVersion) AZO_NOEXCEPT
		{
			if (id != rhi::interface_traits<rhi::instance_api>::Id || minVersion > rhi::interface_traits<rhi::instance_api>::Version)
			{
				return nullptr;
			}

			return &g_Table;
		}

		constexpr rhi::backend_object Published{ .queryInterface = &query_interface };
		inline std::uint32_t g_DestroyCalls = 0;

		void destroy_instance(void * /*impl*/) AZO_NOEXCEPT
		{
			++g_DestroyCalls;
		}

		void reset_table() AZO_NOEXCEPT
		{
			g_DestroyCalls = 0;
			g_Table		   = rhi::instance_api{};

			g_Table.getGraphicsApiId = [](void *) AZO_NOEXCEPT
			{
				return studio_api::Id;
			};
			g_Table.enumerateAdapters = [](void *, std::span<rhi::adapter_info>, std::uint32_t *, rhi::error *) AZO_NOEXCEPT
			{
				return false;
			};
			g_Table.createDevice = [](void *, const rhi::device_desc &, rhi::error *) AZO_NOEXCEPT
			{
				return static_cast<void *>(nullptr);
			};
			g_Table.destroyInstance = &destroy_instance;

			g_Instance.object = &Published;
		}

		[[nodiscard]] rhi::backend_create_info create_info()
		{
			rhi::backend_create_info info{};
			info.info.canonicalName		   = studio_api::CanonicalName;
			info.info.displayName		   = studio_api::DisplayName;
			info.info.supportsSurfaces	   = true;
			info.info.supportsDebugMarkers = false;
			info.createInstance			   = [](const void *, rhi::error *) AZO_NOEXCEPT
			{
				return static_cast<void *>(&g_Instance);
			};

			return info;
		}

		rhi::result<void> register_into(rhi::graphics_api_registry & registry) AZO_NOEXCEPT
		{
			return registry.Register<studio_api>(create_info());
		}

	} // namespace custom

	namespace many
	{

		constexpr std::size_t Count = 24;

		constexpr azo::array<std::string_view, Count> Names
		{
			"studio.rhi.many00",
			"studio.rhi.many01",
			"studio.rhi.many02",
			"studio.rhi.many03",
			"studio.rhi.many04",
			"studio.rhi.many05",
			"studio.rhi.many06",
			"studio.rhi.many07",
			"studio.rhi.many08",
			"studio.rhi.many09",
			"studio.rhi.many10",
			"studio.rhi.many11",
			"studio.rhi.many12",
			"studio.rhi.many13",
			"studio.rhi.many14",
			"studio.rhi.many15",
			"studio.rhi.many16",
			"studio.rhi.many17",
			"studio.rhi.many18",
			"studio.rhi.many19",
			"studio.rhi.many20",
			"studio.rhi.many21",
			"studio.rhi.many22",
			"studio.rhi.many23",
		};

		template <std::size_t N>
		struct numbered_api final : rhi::graphics_api_tag_root
		{
			static constexpr std::string_view CanonicalName = Names.at(N);
			static constexpr std::string_view DisplayName	= Names.at(N);
			static constexpr rhi::graphics_api_id Id		= rhi::make_graphics_api_id(CanonicalName);
		};

		template <std::size_t N>
		rhi::result<void> register_numbered(rhi::graphics_api_registry & registry) AZO_NOEXCEPT
		{
			rhi::backend_create_info info{};
			info.info.canonicalName = numbered_api<N>::CanonicalName;
			info.info.displayName	= numbered_api<N>::DisplayName;
			info.createInstance		= [](const void *, rhi::error *) AZO_NOEXCEPT
			{
				return static_cast<void *>(nullptr);
			};

			return registry.Register<numbered_api<N>>(info);
		}

		[[nodiscard]] std::span<const rhi::backend_entry> entries()
		{
			static const azo::array<rhi::backend_entry, Count> entries = []
			{
				azo::array<rhi::backend_entry, Count> built{};
				[&]<std::size_t... N>(std::index_sequence<N...>)
				{
					((built.at(N) =
							 rhi::backend_entry{
								 .id			= numbered_api<N>::Id,
								 .canonicalName = numbered_api<N>::CanonicalName,
								 .displayName	= numbered_api<N>::DisplayName,
								 .Register		= &register_numbered<N>,
								 .rank			= rhi::backend_rank::eHardware,
							 }),
						...);
				}(std::make_index_sequence<Count>{});
				return built;
			}();

			return entries;
		}

	} // namespace many

	TEST(ShortApiName, TrimsACanonicalNameToWhatACommandLineWouldType)
	{
		static_assert(rhi::short_api_name("azoth.rhi.vulkan") == "vulkan");
		static_assert(rhi::short_api_name("studio.rhi.custom") == "custom");
		static_assert(rhi::short_api_name("null") == "null");
		static_assert(rhi::short_api_name("").empty());

		SUCCEED();
	}

	TEST(AvailableBackendTable, IsNeverEmptyAndEndsWithNull)
	{
		const std::span<const rhi::backend_entry> bundled = rhi::available_backends();

		ASSERT_FALSE(bundled.empty());
		EXPECT_EQ(bundled.back().id, rhi::null_api::Id);
		EXPECT_EQ(bundled.back().rank, rhi::backend_rank::eFallback) << "Null goes last because of what it is, not because of where it was added";
	}

	TEST(AvailableBackendTable, IsOrderedByRankRatherThanByHowItWasBuilt)
	{
		const std::span<const rhi::backend_entry> bundled = rhi::available_backends();

		const auto outranked = std::ranges::adjacent_find(bundled, std::ranges::greater{}, &rhi::backend_entry::rank);
		EXPECT_TRUE(outranked == bundled.end()) << outranked->canonicalName << " outranks " << std::next(outranked)->canonicalName;
	}

	TEST(MakeBackendEntry, DefaultsToHardwareAndCarriesWhateverRankItWasGiven)
	{
		constexpr rhi::backend_entry unstated = rhi::make_backend_entry<custom::studio_api>(&custom::register_into);
		static_assert(unstated.rank == rhi::backend_rank::eHardware);

		constexpr rhi::backend_entry rasterizer = rhi::make_backend_entry<custom::studio_api>(&custom::register_into, rhi::backend_rank::eSoftware);
		static_assert(rasterizer.rank == rhi::backend_rank::eSoftware);

		constexpr rhi::backend_entry standIn = rhi::make_backend_entry<custom::studio_api>(&custom::register_into, rhi::backend_rank::eFallback);
		static_assert(standIn.rank == rhi::backend_rank::eFallback);

		SUCCEED();
	}

	TEST(AvailableBackendTable, CarriesTheIdItsOwnNameHashesTo)
	{
		for (const rhi::backend_entry & backend : rhi::available_backends())
		{
			EXPECT_EQ(backend.id, rhi::graphics_api_id{ azo::rhi::hash::fnv1a64_hash(backend.canonicalName) }) << backend.canonicalName;
			EXPECT_NE(backend.Register, nullptr) << backend.canonicalName << " is listed with no entry point";
			EXPECT_FALSE(backend.displayName.empty()) << backend.canonicalName;
		}
	}

	TEST(AvailableBackendTable, AgreesWithWhatTheSuiteWasBuiltAgainst)
	{
		ASSERT_EQ(rhi::available_backends().size(), test::available_backends().size());
		for (const test::backend & backend : test::available_backends())
		{
			EXPECT_NE(rhi::find_available_backend(backend.id), nullptr) << backend.shortName << " is available to the suite but not to the library";
		}
	}

	TEST(FindAvailableBackend, AcceptsEitherFormOfTheNameAndKnowsNothingOfBackendsItDidNotShip)
	{
		const rhi::backend_entry * byShortName = rhi::find_available_backend("null");
		ASSERT_NE(byShortName, nullptr);
		EXPECT_EQ(byShortName->id, rhi::null_api::Id);
		EXPECT_EQ(rhi::find_available_backend("azoth.rhi.null"), byShortName);
		EXPECT_EQ(rhi::find_available_backend(rhi::null_api::Id), byShortName);

		EXPECT_EQ(rhi::find_available_backend("custom"), nullptr) << "the catalog is what the RHI compiled in, not what a run has";
		EXPECT_EQ(rhi::find_available_backend(""), nullptr);
	}

	TEST(BackendSelection, RegistersEverythingTheBuildHas)
	{
		rhi::backend_selection backends;

		ASSERT_FALSE(backends.is_empty());
		EXPECT_EQ(backends.preferred().size(), rhi::available_backends().size());

		for (const rhi::backend_info & backend : backends.preferred())
		{
			EXPECT_TRUE(backends.registry().is_registered(backend.id)) << name_of(backend);
		}
	}

	TEST(BackendSelection, ReportsWhatEachBackendDeclaredRatherThanACopyOfItsName)
	{
		rhi::backend_selection backends;

		for (const rhi::backend_info & backend : backends.preferred())
		{
			const rhi::backend_info * registered = backends.registry().find(backend.id);
			ASSERT_NE(registered, nullptr) << name_of(backend);
			EXPECT_EQ(registered->canonicalName, backend.canonicalName);
			EXPECT_EQ(registered->displayName, backend.displayName);
			EXPECT_EQ(registered->supportsSurfaces, backend.supportsSurfaces);
		}
	}

	TEST(BackendSelection, KeepsTheTwoViewsOfItsOrderInStep)
	{
		rhi::backend_selection backends;

		const std::span<const rhi::backend_info> preferred = backends.preferred();
		const std::span<const rhi::graphics_api_id> apis   = backends.preferred_apis();

		ASSERT_EQ(preferred.size(), apis.size());
		const auto disagreement = std::ranges::mismatch(preferred, apis, {}, &rhi::backend_info::id);
		EXPECT_EQ(disagreement.in1, preferred.end()) << "the two views disagree at " << std::ranges::distance(preferred.begin(), disagreement.in1);
	}

	TEST(BackendSelection, PutsTheRequestedBackendFirst)
	{
		rhi::backend_selection backends{ rhi::backend_preference{ .requested = "null" } };

		ASSERT_FALSE(backends.is_empty());
		EXPECT_TRUE(backends.honored_request());
		EXPECT_EQ(backends.requested_name(), "null");
		EXPECT_EQ(backends.preferred().front().id, rhi::null_api::Id);

		EXPECT_EQ(backends.preferred().size(), rhi::available_backends().size());
	}

	TEST(BackendSelection, FallsBackToWhatTheRunHasWhenTheRequestNamesSomethingElse)
	{
		rhi::backend_selection backends{ rhi::backend_preference{ .requested = "notabackend" } };

		EXPECT_FALSE(backends.honored_request());
		EXPECT_EQ(backends.requested_name(), "notabackend");
		EXPECT_EQ(backends.preferred().size(), rhi::available_backends().size());
	}

	TEST(BackendSelection, LeavesEveryFallbackOutWhenAskedToRatherThanSilentlyDrawingNothing)
	{
		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested	 = "notabackend",
				.includeNull = false,
			},
		};

		for (const rhi::backend_info & backend : backends.preferred())
		{
			const rhi::backend_entry * entry = rhi::find_available_backend(backend.id);
			ASSERT_NE(entry, nullptr) << name_of(backend);
			EXPECT_NE(entry->rank, rhi::backend_rank::eFallback) << name_of(backend) << " draws nothing and was left in anyway";
		}

		const std::size_t fallbacks =
			static_cast<std::size_t>(std::ranges::count(rhi::available_backends(), rhi::backend_rank::eFallback, &rhi::backend_entry::rank));
		EXPECT_EQ(backends.preferred().size(), rhi::available_backends().size() - fallbacks);
	}

	TEST(BackendSelection, StillHonorsNullWhenItIsTheOneAskedForByName)
	{
		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested	 = "null",
				.includeNull = false,
			},
		};

		ASSERT_FALSE(backends.is_empty());
		EXPECT_TRUE(backends.honored_request());
		EXPECT_EQ(backends.preferred().front().id, rhi::null_api::Id);
	}

	TEST(BackendSelection, KeepsOnlyTheNamedBackendWhenTheRequestIsForced)
	{
		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested = "null",
				.request   = rhi::backend_request::eForce,
			},
		};

		ASSERT_FALSE(backends.is_empty());
		EXPECT_TRUE(backends.honored_request());
		EXPECT_EQ(backends.request(), rhi::backend_request::eForce);
		EXPECT_EQ(backends.preferred().size(), 1u) << "a backend the run was not forced onto was left in the order behind the one it was";
		EXPECT_EQ(backends.preferred().front().id, rhi::null_api::Id);
	}

	TEST(BackendSelection, LeavesTheOrderEmptyWhenAForcedRequestNamesNothingThisBuildHas)
	{
		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested = "notabackend",
				.request   = rhi::backend_request::eForce,
			},
		};

		EXPECT_FALSE(backends.honored_request());
		EXPECT_TRUE(backends.is_empty()) << "the run was forced onto a backend this build has no entry for and something else answered anyway";
	}

	TEST(BackendSelection, StillTakesTheWholeOrderWhenTheRequestIsOnlyATry)
	{
		rhi::backend_selection backends{ rhi::backend_preference{ .requested = "null" } };

		EXPECT_EQ(backends.request(), rhi::backend_request::eTry);
		EXPECT_TRUE(backends.honored_request());
		EXPECT_EQ(backends.preferred().front().id, rhi::null_api::Id);
		EXPECT_EQ(backends.preferred().size(), rhi::available_backends().size()) << "eTry is a preference and dropped the rest of the order";
	}

	TEST(BackendSelection, PrefersAnExplicitRequestOverTheEnvironment)
	{
		const rhi::backend_selection fromRequest
		{
			rhi::backend_preference{
				.requested			= "null",
				.consultEnvironment = true,
			},
		};
		EXPECT_EQ(fromRequest.requested_name(), "null");

		const rhi::backend_selection ignoringEnvironment
		{
			rhi::backend_preference{
				.requested			= nullptr,
				.consultEnvironment = false,
			},
		};
		EXPECT_FALSE(ignoringEnvironment.requested_name().empty()) << "with nothing requested the build default should still name something";
	}

	TEST(BackendSelection, CreatesOnTheOneBackendItWasNamedRatherThanThePreferredOrder)
	{
		rhi::backend_selection backends;

		rhi::instance_desc desc{};
		desc.applicationName = "backend_selection_test";
		desc.validation		 = rhi::validation_mode::eOff;

		const rhi::result<rhi::unique_instance> instance = backends.create_instance(rhi::null_api::Id, desc);
		ASSERT_TRUE(test::ok(instance));
		EXPECT_TRUE(instance.value().is_valid());
		EXPECT_EQ(instance.value().get().get_graphics_api_id(), rhi::null_api::Id);
	}

	TEST(BackendSelection, ReportsAnUnsupportedApiForABackendNothingRegistered)
	{
		rhi::backend_selection backends;

		const rhi::result<rhi::unique_instance> instance = backends.create_instance(rhi::make_graphics_api_id("azoth.rhi.notabackend"), rhi::instance_desc{});
		EXPECT_TRUE(test::failed(instance, rhi::error_code::eUnsupportedApi));
		EXPECT_TRUE(test::error_is_populated(instance.get_error()));
	}

	TEST(BackendSelection, TakesABackendOfYourOwnOnTheSameFootingAsTheOnesItShipped)
	{
		custom::reset_table();

		rhi::backend_selection backends;
		const std::size_t bundled = backends.preferred().size();

		ASSERT_TRUE(test::ok(backends.add<custom::studio_api>(custom::create_info())));

		ASSERT_EQ(backends.preferred().size(), bundled + 1);
		EXPECT_EQ(backends.preferred().back().id, custom::studio_api::Id) << "an unrequested backend joins at the back";
		EXPECT_TRUE(backends.registry().is_registered(custom::studio_api::Id));

		const rhi::backend_info * found = backends.registry().find("custom");
		ASSERT_NE(found, nullptr);
		EXPECT_EQ(found->id, custom::studio_api::Id);
		EXPECT_EQ(backends.registry().find("studio.rhi.custom"), found);
		EXPECT_EQ(found->displayName, custom::studio_api::DisplayName);
	}

	TEST(BackendSelection, TakesABackendThatRegistersItself)
	{
		custom::reset_table();

		rhi::backend_selection backends;
		ASSERT_TRUE(test::ok(backends.add(rhi::make_backend_entry<custom::studio_api>(&custom::register_into))));

		EXPECT_EQ(backends.preferred().back().id, custom::studio_api::Id);
		EXPECT_NE(backends.registry().find(custom::studio_api::Id), nullptr);
	}

	TEST(BackendSelection, HonorsARequestForABackendAddedAfterConstruction)
	{
		custom::reset_table();

		rhi::backend_selection backends{ rhi::backend_preference{ .requested = "custom" } };
		ASSERT_FALSE(backends.honored_request());
		const std::size_t bundled = backends.preferred().size();

		ASSERT_TRUE(test::ok(backends.add<custom::studio_api>(custom::create_info())));

		EXPECT_TRUE(backends.honored_request());
		ASSERT_EQ(backends.preferred().size(), bundled + 1);
		EXPECT_EQ(backends.preferred().front().id, custom::studio_api::Id);
		EXPECT_EQ(backends.preferred_apis().front(), custom::studio_api::Id);

		const std::span<const rhi::backend_info> after = backends.preferred().subspan(1);
		const auto disagreement = std::ranges::mismatch(after, rhi::available_backends().first(bundled), {}, &rhi::backend_info::id, &rhi::backend_entry::id);
		EXPECT_EQ(disagreement.in1, after.end()) << "the bundled order differs at " << std::ranges::distance(after.begin(), disagreement.in1);
	}

	TEST(BackendSelection, LetsYouPutYourOwnBackendAheadOfTheBundledOnes)
	{
		custom::reset_table();

		rhi::backend_selection backends{ rhi::backend_preference{ .includeAvailable = false } };
		ASSERT_TRUE(backends.is_empty());
		ASSERT_FALSE(backends.requested_name().empty()) << "the build default should still name something for this to be a real test";

		ASSERT_TRUE(test::ok(backends.add<custom::studio_api>(custom::create_info())));
		ASSERT_TRUE(test::ok(backends.add_available()));

		EXPECT_EQ(backends.preferred().front().id, custom::studio_api::Id);
		EXPECT_EQ(backends.preferred().size(), rhi::available_backends().size() + 1);
	}

	TEST(BackendSelection, StillLetsAnAskedForBackendPastOneAddedByHand)
	{
		custom::reset_table();

		rhi::backend_selection backends
		{
			rhi::backend_preference{
				.requested		  = "null",
				.includeAvailable = false,
			},
		};

		ASSERT_TRUE(test::ok(backends.add<custom::studio_api>(custom::create_info())));
		ASSERT_EQ(backends.preferred().front().id, custom::studio_api::Id) << "nothing has answered to the request yet";

		ASSERT_TRUE(test::ok(backends.add_available()));

		ASSERT_GE(backends.preferred().size(), 2u);
		EXPECT_TRUE(backends.honored_request());
		EXPECT_EQ(backends.preferred().front().id, rhi::null_api::Id) << "an explicit request did not outrank insertion order";
		EXPECT_EQ(backends.preferred_apis().front(), rhi::null_api::Id);

		EXPECT_EQ(backends.preferred().subspan(1).front().id, custom::studio_api::Id);
	}

	TEST(BackendSelection, AddsTheBundledOnesAroundWhateverIsAlreadyRegistered)
	{
		rhi::backend_selection backends{ rhi::backend_preference{ .includeAvailable = false } };
		ASSERT_TRUE(test::ok(backends.add(*rhi::find_available_backend(rhi::null_api::Id))));
		ASSERT_EQ(backends.preferred().size(), 1u);

		ASSERT_TRUE(test::ok(backends.add_available()));

		EXPECT_EQ(backends.preferred().size(), rhi::available_backends().size()) << "Null was registered twice or the rest were skipped";
		EXPECT_EQ(backends.preferred().front().id, rhi::null_api::Id);
	}

	TEST(BackendSelection, CreatesOnABackendOfYourOwnThroughTheSameCall)
	{
		custom::reset_table();

		rhi::backend_selection backends{ rhi::backend_preference{ .requested = "custom" } };
		ASSERT_TRUE(test::ok(backends.add<custom::studio_api>(custom::create_info())));

		{
			const rhi::result<rhi::unique_instance> instance = backends.create_instance();
			ASSERT_TRUE(test::ok(instance));
			EXPECT_TRUE(instance.value().is_valid());
			EXPECT_EQ(instance.value().get().get_graphics_api_id(), custom::studio_api::Id) << "the preferred order did not reach the custom backend first";
		}

		EXPECT_EQ(custom::g_DestroyCalls, 1u) << "the owner released it on the way out";
	}

	TEST(BackendSelection, RefusesTheSameBackendTwiceRatherThanListingItTwice)
	{
		custom::reset_table();

		rhi::backend_selection backends;
		ASSERT_TRUE(test::ok(backends.add<custom::studio_api>(custom::create_info())));
		const std::size_t after = backends.preferred().size();

		const rhi::result<void> again = backends.add<custom::studio_api>(custom::create_info());
		EXPECT_TRUE(test::failed(again, rhi::error_code::eInvalidState));
		EXPECT_EQ(backends.preferred().size(), after) << "a rejected registration still joined the order";
	}

	TEST(BackendSelection, ReportsAnEntryWithNoEntryPointRatherThanTakingIt)
	{
		rhi::backend_selection backends;

		const rhi::result<void> added = backends.add(rhi::backend_entry{});
		EXPECT_TRUE(test::failed(added, rhi::error_code::eInvalidArgument));
		EXPECT_TRUE(test::error_is_populated(added.get_error()));
	}

	TEST(BackendSelection, CatalogBeyondSixteen)
	{
		rhi::backend_selection backends{ rhi::backend_preference{ .includeAvailable = false } };

		for (const rhi::backend_entry & entry : many::entries())
		{
			ASSERT_TRUE(test::ok(backends.add(entry))) << "adding " << entry.canonicalName << " was refused";
		}

		ASSERT_EQ(backends.preferred().size(), many::Count) << "the order dropped backends past a ceiling";

		for (const rhi::backend_entry & entry : many::entries())
		{
			const std::span<const rhi::backend_info> order = backends.preferred();
			const auto found							   = std::ranges::find(order, entry.id, &rhi::backend_info::id);
			EXPECT_NE(found, order.end()) << entry.canonicalName << " registered but is not in the order";
			EXPECT_NE(backends.registry().find(entry.id), nullptr) << entry.canonicalName << " is in the order but not in the registry";
		}

		const std::span<const rhi::graphics_api_id> apis   = backends.preferred_apis();
		const std::span<const rhi::backend_info> preferred = backends.preferred();
		EXPECT_EQ(apis.size(), preferred.size());
		const auto disagreement = std::ranges::mismatch(apis, preferred, {}, {}, &rhi::backend_info::id);
		EXPECT_EQ(disagreement.in1, apis.end()) << "the id order and the info order disagree at " << std::ranges::distance(apis.begin(), disagreement.in1);
	}

	TEST(BackendSelection, ConcurrentRegistration)
	{
		constexpr std::size_t threads = 4;
		static_assert(many::Count % threads == 0, "the entries have to divide evenly for each thread to take a run");
		constexpr std::size_t perThread = many::Count / threads;

		rhi::backend_selection backends{ rhi::backend_preference{ .includeAvailable = false } };

		std::atomic<std::size_t> refused{ 0 };
		azo::vector<std::thread> workers;
		workers.reserve(threads);

		for (std::size_t worker = 0; worker < threads; ++worker)
		{
			workers.emplace_back(
				[&, worker]
				{
					for (const rhi::backend_entry & entry : many::entries().subspan(worker * perThread, perThread))
					{
						if (!backends.add(entry))
						{
							refused.fetch_add(1, std::memory_order_relaxed);
						}
					}
				});
		}

		for (std::thread & thread : workers)
		{
			thread.join();
		}

		EXPECT_EQ(refused.load(), 0u) << "a registration was refused, and every thread took a disjoint run so none of them collided";
		ASSERT_EQ(backends.preferred().size(), many::Count) << "registrations were lost between threads";

		for (const rhi::backend_entry & entry : many::entries())
		{
			const std::span<const rhi::backend_info> order = backends.preferred();
			EXPECT_NE(std::ranges::find(order, entry.id, &rhi::backend_info::id), order.end()) << entry.canonicalName << " was lost";
		}
	}

	[[nodiscard]] const test::backend & current_backend() AZO_NOEXCEPT
	{
		static const test::backend fabricated{ .displayName = "a fabricated backend" };

		return fabricated;
	}

	void require_a_call_that_answered(const bool succeeded, const rhi::error_code code)
	{
		const rhi::error refusal{ .code = code };
		AZO_RHI_REQUIRE_SUPPORTED(succeeded, refusal, "a fabricated call");
	}

	TEST(RequireSupported, FailsRatherThanSkipsWhenACallIsRefusedForAnythingButAMissingCapability)
	{
		EXPECT_FATAL_FAILURE(require_a_call_that_answered(false, rhi::error_code::eInvalidArgument), "for a reason other than a missing capability");
		EXPECT_FATAL_FAILURE(require_a_call_that_answered(false, rhi::error_code::eUnsupportedFormat), "for a reason other than a missing capability");
		EXPECT_FATAL_FAILURE(require_a_call_that_answered(false, rhi::error_code::eOk), "for a reason other than a missing capability");
		EXPECT_NO_FATAL_FAILURE(require_a_call_that_answered(true, rhi::error_code::eInvalidArgument));
		EXPECT_FALSE(testing::Test::IsSkipped()) << "a call that succeeded or failed outright was taken as a skip";
	}

} // namespace
