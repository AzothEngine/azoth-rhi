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

#pragma once

#include "azoth/base/pp/join.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/atomic/spin_lock.hpp"
#include "azoth/core/stl/small_vector.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <string>
#include <string_view>

namespace azo::rhi
{

	enum class backend_rank : std::uint8_t
	{
		eHardware,

		eSoftware,

		eFallback,
	};

	struct backend_entry final
	{
		graphics_api_id id{};

		std::string_view canonicalName;

		std::string_view displayName;

		rhi::result<void> (*Register)(graphics_api_registry &) AZO_NOEXCEPT = nullptr;

		backend_rank rank = backend_rank::eHardware;
	};

	template <graphics_api_tag Api>
	[[nodiscard]] constexpr backend_entry make_backend_entry(
		rhi::result<void> (*const registerInto)(graphics_api_registry &) AZO_NOEXCEPT, const backend_rank rank = backend_rank::eHardware) AZO_NOEXCEPT
	{
		return backend_entry{
			.id			   = Api::Id,
			.canonicalName = Api::CanonicalName,
			.displayName   = Api::DisplayName,
			.Register	   = registerInto,
			.rank		   = rank,
		};
	}

	[[nodiscard]] AZO_RHI_API std::span<const backend_entry> available_backends() AZO_NOEXCEPT;

	[[nodiscard]] AZO_RHI_API const backend_entry * find_available_backend(std::string_view name) AZO_NOEXCEPT;

	[[nodiscard]] AZO_RHI_API const backend_entry * find_available_backend(graphics_api_id id) AZO_NOEXCEPT;

	class AZO_RHI_API static_backend_registration final
	{
	public:
		explicit static_backend_registration(const backend_entry & entry) AZO_NOEXCEPT;

		static_backend_registration(const static_backend_registration &)			 = delete;
		static_backend_registration & operator=(const static_backend_registration &) = delete;
		static_backend_registration(static_backend_registration &&)					 = delete;
		static_backend_registration & operator=(static_backend_registration &&)		 = delete;

		~static_backend_registration() = default;

		[[nodiscard]] const backend_entry & entry() const AZO_NOEXCEPT;

		[[nodiscard]] const static_backend_registration * next() const AZO_NOEXCEPT;

	private:
		backend_entry m_entry;
		const static_backend_registration * m_next = nullptr;
	};

	[[nodiscard]] AZO_RHI_API const static_backend_registration * self_registered_backends() AZO_NOEXCEPT;

#define AZO_RHI_REGISTER_BACKEND(entry)                                                                                                                        \
	static const ::azo::rhi::static_backend_registration AZO_PP_JOIN(azoRhiSelfRegistered, __LINE__)                                                           \
	{                                                                                                                                                          \
		(entry)                                                                                                                                                \
	}

	AZO_RHI_API rhi::result<void> register_backend(graphics_api_registry & registry, graphics_api_id id);

	template <graphics_api_tag Api>
	rhi::result<void> register_backend(graphics_api_registry & registry)
	{
		return register_backend(registry, Api::Id);
	}

	enum class backend_request : std::uint8_t
	{
		eTry, //!< Tries the requested backend first and allows fallbacks.

		eForce, //!< Skips other backends when one was requested.
	};

	struct backend_preference final
	{
		const char * requested = nullptr;

		bool consultEnvironment = true;

		bool includeAvailable = true;

		bool includeNull = true;

		backend_request request = backend_request::eTry;
	};

	class backend_selection final
	{
	public:
		AZO_RHI_API explicit backend_selection(const backend_preference & preference = {});

		backend_selection(const backend_selection &)			 = delete;
		backend_selection & operator=(const backend_selection &) = delete;

		AZO_RHI_API backend_selection(backend_selection && other) AZO_NOEXCEPT;
		AZO_RHI_API backend_selection & operator=(backend_selection && other) AZO_NOEXCEPT;

		~backend_selection() = default;

		AZO_RHI_API rhi::result<void> add(const backend_entry & entry);

		AZO_RHI_API rhi::result<void> add_all(std::span<const backend_entry> entries);

		AZO_RHI_API rhi::result<void> add_available();

		AZO_RHI_API rhi::result<void> add_self_registered();

		AZO_RHI_API rhi::result<void> add_module(std::span<const backend_entry> entries);

		AZO_RHI_API rhi::result<void> add_catalog();

		template <graphics_api_tag Api>
		rhi::result<void> add(const backend_create_info & createInfo)
		{
			const std::scoped_lock guard(m_guard);

			const std::size_t before		   = registeredCount();
			const rhi::result<void> registered = m_registry.Register<Api>(createInfo);
			if (!registered)
			{
				return registered;
			}

			recordFrom(before);

			return {};
		}

		[[nodiscard]] AZO_RHI_API std::span<const backend_info> preferred() const AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API std::span<const graphics_api_id> preferred_apis() const AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API bool is_empty() const AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API std::string_view requested_name() const AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API bool honored_request() const AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API backend_request request() const AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API graphics_api_registry & registry() AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API const graphics_api_registry & registry() const AZO_NOEXCEPT;

		[[nodiscard]] AZO_RHI_API rhi::result<unique_instance> create_instance(const instance_desc & desc = {});

		[[nodiscard]] AZO_RHI_API rhi::result<unique_device> create_device(const device_desc & desc = {});

		[[nodiscard]] AZO_RHI_API rhi::result<unique_instance> create_instance(graphics_api_id api, const instance_desc & desc);

		[[nodiscard]] AZO_RHI_API rhi::result<unique_device> create_device(graphics_api_id api, const device_desc & desc);

	private:
		[[nodiscard]] AZO_RHI_API std::size_t registeredCount() const AZO_NOEXCEPT;

		AZO_RHI_API rhi::result<void> addOne(const backend_entry & entry);
		AZO_RHI_API void take(const backend_entry & entry, rhi::result<void> & firstFailure);
		AZO_RHI_API rhi::result<void> addInOrder(std::span<const backend_entry> entries);
		AZO_RHI_API void recordFrom(std::size_t firstNew);
		AZO_RHI_API void record(const backend_info & info);

		mutable AZO_RHI_PROFILE_LOCKABLE(spin_lock, m_guard, "rhi.backendSelection");

		graphics_api_registry m_registry;

		azo::small_vector<backend_info, 4> m_preferred;
		azo::small_vector<graphics_api_id, 4> m_preferredApis;

		std::string m_requestedName;
		bool m_wasAskedFor		  = false;
		bool m_honoredRequest	  = false;
		bool m_includeNull		  = true;
		backend_request m_request = backend_request::eTry;
	};

} // namespace azo::rhi
