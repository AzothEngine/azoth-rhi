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

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/__detail/resource_tables.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/backend/support/__detail/subresource.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/validation/registry.hpp"
#include "azoth/core/stl/flat_hash_map.hpp"
#include "azoth/core/stl/vector.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <limits>
#include <span>
#include <thread>
#include <type_traits>
#include <utility>

namespace azo::rhi::validation
{

	class device_validator;

	struct wrapped_device;

	struct wrapped_object
	{
		const backend_object * object = nullptr;
		void * inner				  = nullptr;

		wrapped_device * device		 = nullptr;
		device_validator * validator = nullptr;

		wrapped_object * nextChild			  = nullptr;
		void * self							  = nullptr;
		void (*releaseChild)(void *) AZO_NOEXCEPT = nullptr;
	};

	inline constexpr const char * EmptyWorkWarning = "a command that names no work was recorded, so it did nothing";

	class device_validator final
	{
	public:
		explicit device_validator(const validation_mode mode) AZO_NOEXCEPT : m_mode(mode) {}

		device_validator(const device_validator &)			   = delete;
		device_validator & operator=(const device_validator &) = delete;
		device_validator(device_validator &&)				   = delete;
		device_validator & operator=(device_validator &&)	   = delete;
		~device_validator()									   = default;

		[[nodiscard]] handle_registry & handles() AZO_NOEXCEPT
		{
			return m_handles;
		}

		[[nodiscard]] validation_mode mode() const AZO_NOEXCEPT
		{
			return m_mode;
		}

		void set_mode(const validation_mode mode) AZO_NOEXCEPT
		{
			m_mode = mode;
		}

		[[nodiscard]] bool checks_state() const AZO_NOEXCEPT
		{
			return m_mode == validation_mode::eDeveloper || m_mode == validation_mode::eCapture;
		}

		bool fail(rhi::error * error, const char * message) AZO_NOEXCEPT
		{
			m_failures.fetch_add(1, std::memory_order_relaxed);

			if (error != nullptr)
			{
				*error = rhi::error{
					.code	 = error_code::eValidationFailed,
					.message = message,
				};
			}

			return false;
		}

		template <class T>
		[[nodiscard]] T fail_value(rhi::error * error, const char * message) AZO_NOEXCEPT
		{
			AZO_DISCARD(fail(error, message));

			return T{};
		}

		[[nodiscard]] std::uint64_t failures() const AZO_NOEXCEPT
		{
			return m_failures.load(std::memory_order_relaxed);
		}

		void report_to(const validation_message_callback onMessage, void * userData) AZO_NOEXCEPT
		{
			m_onMessage		  = onMessage;
			m_messageUserData = userData;
		}

		void warn(const char * message) AZO_NOEXCEPT
		{
			m_warnings.fetch_add(1, std::memory_order_relaxed);

			if (m_onMessage != nullptr)
			{
				m_onMessage(validation_message_severity::eWarning, message, m_messageUserData);
			}
		}

		void warn_of_empty_work(const std::uint32_t times = 1) AZO_NOEXCEPT
		{
			for (std::uint32_t warned = 0; warned < times; ++warned)
			{
				warn(EmptyWorkWarning);
			}
		}

		[[nodiscard]] std::uint64_t warnings() const AZO_NOEXCEPT
		{
			return m_warnings.load(std::memory_order_relaxed);
		}

	private:
		handle_registry m_handles;
		std::atomic<std::uint64_t> m_failures{ 0 };
		std::atomic<std::uint64_t> m_warnings{ 0 };
		validation_message_callback m_onMessage = nullptr;
		void * m_messageUserData				= nullptr;
		validation_mode m_mode					= validation_mode::eOff;
	};

	struct wrapped_device final : wrapped_object
	{
		device_blocks blocks{};

		device_validator ownedValidator{ validation_mode::eOff };

		std::atomic<wrapped_object *> children{ nullptr };

		std::atomic<std::uint64_t> nextArenaId{ 1 };
	};

	struct wrapped_queue final : wrapped_object
	{
		queue_blocks blocks{};

		queue_type type = queue_type::eGraphics;
	};

	struct wrapped_command_list;

	struct wrapped_command_pool final : wrapped_object
	{
		const command_pool_api * blocks = nullptr;

		queue_type queueType = queue_type::eGraphics;

		azo::flat_hash_map<void *, wrapped_command_list *> lists;
	};

	struct tracked_subrange final
	{
		registered_handle resource{};
		std::uint32_t aspects	 = 0;
		std::uint32_t mipBegin	 = 0;
		std::uint32_t mipEnd	 = 0;
		std::uint32_t layerBegin = 0;
		std::uint32_t layerEnd	 = 0;
		std::uint64_t byteBegin	 = 0;
		std::uint64_t byteEnd	 = std::numeric_limits<std::uint64_t>::max();
		std::uint32_t state		 = 0;
	};

	struct pending_ownership final
	{
		registered_handle resource{};

		ownership_op firstOp		= ownership_op::eNone;
		queue_type firstCounterpart = queue_type::eGraphics;
		queue_type recordedOn		= queue_type::eGraphics;

		std::uint8_t owner = 0;
		bool owned		   = false;
	};

	struct pending_arrival final
	{
		registered_handle resource{};
		std::uint32_t use = 0;
		bool known		  = false;
	};

	struct wrapped_command_list final : wrapped_object
	{
		bool checksThread = false;

		std::thread::id recordingThread;

		command_list_blocks blocks{};

		bool recording		 = false;
		bool rendering		 = false;
		bool graphicsBound	 = false;
		bool computeBound	 = false;
		bool rayTracingBound = false;

		queue_type queueType = queue_type::eGraphics;

		azo::vector<tracked_subrange> recordedStates;
		azo::vector<tracked_subrange> requiredStates;

		azo::vector<pending_ownership> pendingOwnership;

		azo::vector<pending_arrival> pendingArrivals;
	};

	struct wrapped_descriptor_arena final : wrapped_object
	{
		const descriptor_arena_api * blocks = nullptr;

		std::uint64_t id = 0;
	};

	struct wrapped_swapchain final : wrapped_object
	{
		const swapchain_api * blocks = nullptr;
	};

	template <class Block>
	struct block_wrapper;

	template <class Wrapper>
	struct wrapped_by
	{
		using type = Wrapper;
	};

	template <>
	struct block_wrapper<core_device_api> final : wrapped_by<wrapped_device>
	{
	};

	template <>
	struct block_wrapper<present_api> final : wrapped_by<wrapped_device>
	{
	};

	template <>
	struct block_wrapper<placed_memory_api> final : wrapped_by<wrapped_device>
	{
	};

	template <>
	struct block_wrapper<ray_tracing_api> final : wrapped_by<wrapped_device>
	{
	};

	template <>
	struct block_wrapper<query_api> final : wrapped_by<wrapped_device>
	{
	};

	template <>
	struct block_wrapper<pipeline_cache_api> final : wrapped_by<wrapped_device>
	{
	};

	template <>
	struct block_wrapper<residency_api> final : wrapped_by<wrapped_device>
	{
	};

	template <>
	struct block_wrapper<deferred_release_api> final : wrapped_by<wrapped_device>
	{
	};

	template <>
	struct block_wrapper<resource_introspection_api> final : wrapped_by<wrapped_device>
	{
	};

	template <>
	struct block_wrapper<adoption_api> final : wrapped_by<wrapped_device>
	{
	};

	template <>
	struct block_wrapper<external_sharing_api> final : wrapped_by<wrapped_device>
	{
	};

	template <>
	struct block_wrapper<queue_api> final : wrapped_by<wrapped_queue>
	{
	};

	template <>
	struct block_wrapper<sparse_api> final : wrapped_by<wrapped_queue>
	{
	};

	template <>
	struct block_wrapper<command_pool_api> final : wrapped_by<wrapped_command_pool>
	{
	};

	template <>
	struct block_wrapper<descriptor_arena_api> final : wrapped_by<wrapped_descriptor_arena>
	{
	};

	template <>
	struct block_wrapper<render_command_api> final : wrapped_by<wrapped_command_list>
	{
	};

	template <>
	struct block_wrapper<aliasing_command_api> final : wrapped_by<wrapped_command_list>
	{
	};

	template <>
	struct block_wrapper<ray_tracing_command_api> final : wrapped_by<wrapped_command_list>
	{
	};

	template <>
	struct block_wrapper<query_command_api> final : wrapped_by<wrapped_command_list>
	{
	};

	template <>
	struct block_wrapper<pass_timestamp_api> final : wrapped_by<wrapped_command_list>
	{
	};

	template <>
	struct block_wrapper<profile_zone_api> final : wrapped_by<wrapped_command_list>
	{
	};

	template <>
	struct block_wrapper<indirect_api> final : wrapped_by<wrapped_command_list>
	{
	};

	template <>
	struct block_wrapper<indirect_count_api> final : wrapped_by<wrapped_command_list>
	{
	};

	template <>
	struct block_wrapper<native_escape_api> final : wrapped_by<wrapped_command_list>
	{
	};

	template <>
	struct block_wrapper<swapchain_api> final : wrapped_by<wrapped_swapchain>
	{
	};

	template <class Block>
	using block_wrapper_of = block_wrapper<Block>::type;

	template <class Block>
	[[nodiscard]] const Block * inner_block(block_wrapper_of<Block> * self) AZO_NOEXCEPT;

	template <auto Member>
	struct forward;

	template <class T>
	inline constexpr bool IsHandle = false;

	template <class Tag>
	inline constexpr bool IsHandle<azo::handle<Tag>> = true;

	template <class Block, class R, class... Args, R (*Block::*Member)(void *, Args...) AZO_NOEXCEPT>
	struct forward<Member>
	{
		static_assert(!IsHandle<R>, "an entry returning a handle must use vending so the registry records it");

		static R call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self = static_cast<block_wrapper_of<Block> *>(impl);

			return (inner_block<Block>(self)->*Member)(self->inner, args...);
		}
	};

	[[nodiscard]] inline rhi::error * pick_error(rhi::error * found, rhi::error * candidate) AZO_NOEXCEPT
	{
		return candidate != nullptr ? candidate : found;
	}

	template <class T>
	[[nodiscard]] rhi::error * pick_error(rhi::error * found, const T & /*unused*/) AZO_NOEXCEPT
	{
		return found;
	}

	template <class T>
	[[nodiscard]] bool argument_is_usable(device_validator & /*unused*/, const T & /*unused*/) AZO_NOEXCEPT
	{
		return true;
	}

	template <class Tag>
	requires requires { detail_rhi::resource_type_of<azo::handle<Tag>>::Value; }
	[[nodiscard]] bool argument_is_usable(device_validator & validator, const azo::handle<Tag> handle) AZO_NOEXCEPT
	{
		if (!handle.is_valid())
		{
			return true;
		}

		return validator.handles().lookup(registered_handle{
				   .type	   = detail_rhi::resource_type_of<azo::handle<Tag>>::Value,
				   .index	   = handle.index,
				   .generation = handle.generation,
			   }) != nullptr;
	}

	template <class T>
	[[nodiscard]] bool argument_is_live(device_validator & /*unused*/, const T & /*unused*/) AZO_NOEXCEPT
	{
		return true;
	}

	template <class Tag>
	requires requires { detail_rhi::resource_type_of<azo::handle<Tag>>::Value; }
	[[nodiscard]] bool argument_is_live(device_validator & validator, const azo::handle<Tag> handle) AZO_NOEXCEPT
	{
		return handle.is_valid() && argument_is_usable(validator, handle);
	}

	template <class... Handles>
	[[nodiscard]] bool all_usable(device_validator & validator, const Handles &... handles) AZO_NOEXCEPT
	{
		bool usable = true;
		((usable = usable && argument_is_usable(validator, handles)), ...);

		return usable;
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const placed_buffer_desc & desc) AZO_NOEXCEPT
	{
		return all_usable(validator, desc.heap);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const placed_texture_desc & desc) AZO_NOEXCEPT
	{
		return all_usable(validator, desc.heap);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const pipeline_layout_desc & desc) AZO_NOEXCEPT
	{
		for (const descriptor_set_layout_handle layout : desc.sets)
		{
			if (!all_usable(validator, layout))
			{
				return false;
			}
		}

		return true;
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const graphics_pipeline_desc & desc) AZO_NOEXCEPT
	{
		return all_usable(validator, desc.layout, desc.pipelineCache);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const compute_pipeline_desc & desc) AZO_NOEXCEPT
	{
		return all_usable(validator, desc.layout, desc.pipelineCache);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const ray_tracing_pipeline_desc & desc) AZO_NOEXCEPT
	{
		return all_usable(validator, desc.layout, desc.pipelineCache);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const acceleration_structure_desc & desc) AZO_NOEXCEPT
	{
		return all_usable(validator, desc.storage);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const descriptor_set_alloc_desc & desc) AZO_NOEXCEPT
	{
		return all_usable(validator, desc.layout);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const retire_point & point) AZO_NOEXCEPT
	{
		return all_usable(validator, point.timeline);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const timeline_point & point) AZO_NOEXCEPT
	{
		return all_usable(validator, point.timeline);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const destroy_desc & desc) AZO_NOEXCEPT
	{
		return all_usable(validator, desc.safeAfter);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const rendering_attachment & attachment) AZO_NOEXCEPT
	{
		return all_usable(validator, attachment.view);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const buffer_barrier & barrier) AZO_NOEXCEPT
	{
		return all_usable(validator, barrier.buffer);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const texture_barrier & barrier) AZO_NOEXCEPT
	{
		return all_usable(validator, barrier.texture);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const alias_barrier & barrier) AZO_NOEXCEPT
	{
		return all_usable(validator, barrier.beforeBuffer, barrier.beforeTexture, barrier.afterBuffer, barrier.afterTexture);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const native_touched_buffer & touched) AZO_NOEXCEPT
	{
		return all_usable(validator, touched.buffer);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const native_touched_texture & touched) AZO_NOEXCEPT
	{
		return all_usable(validator, touched.texture);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const residency_priority_desc & desc) AZO_NOEXCEPT
	{
		return all_usable(validator, desc.buffer, desc.texture);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const sparse_buffer_bind & bind) AZO_NOEXCEPT
	{
		return all_usable(validator, bind.buffer, bind.page.heap);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const sparse_texture_bind & bind) AZO_NOEXCEPT
	{
		return all_usable(validator, bind.texture, bind.page.heap);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const shader_binding_table_desc & sbt) AZO_NOEXCEPT
	{
		return all_usable(validator, sbt.rayGeneration.buffer, sbt.miss.buffer, sbt.hit.buffer, sbt.callable.buffer);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const acceleration_structure_build_desc & build) AZO_NOEXCEPT
	{
		if (!all_usable(validator, build.dst, build.src, build.instanceBuffer, build.scratchBuffer))
		{
			return false;
		}

		for (const acceleration_structure_geometry_desc & geometry : build.geometries)
		{
			if (!all_usable(validator, geometry.vertexBuffer, geometry.indexBuffer))
			{
				return false;
			}
		}

		return true;
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const descriptor_write_buffer & write) AZO_NOEXCEPT
	{
		return all_usable(validator, write.set, write.buffer);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const descriptor_write_texture & write) AZO_NOEXCEPT
	{
		return all_usable(validator, write.set, write.view, write.sampler);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const descriptor_write_sampler & write) AZO_NOEXCEPT
	{
		return all_usable(validator, write.set, write.sampler);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const descriptor_write_acceleration_structure & write) AZO_NOEXCEPT
	{
		return all_usable(validator, write.set, write.accelerationStructure);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const descriptor_set_layout_desc & desc) AZO_NOEXCEPT
	{
		for (const descriptor_binding & binding : desc.bindings)
		{
			for (const sampler_handle sampler : binding.immutableSamplers)
			{
				if (!all_usable(validator, sampler))
				{
					return false;
				}
			}
		}

		return true;
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const submit_desc & desc) AZO_NOEXCEPT
	{
		for (const timeline_point & point : desc.waits)
		{
			if (!argument_is_usable(validator, point))
			{
				return false;
			}
		}

		for (const timeline_point & point : desc.signals)
		{
			if (!argument_is_usable(validator, point))
			{
				return false;
			}
		}

		return true;
	}

	template <class T>
	[[nodiscard]] bool argument_is_usable(device_validator & validator, const std::span<const T> items) AZO_NOEXCEPT
	{
		for (const T & item : items)
		{
			if (!argument_is_usable(validator, item))
			{
				return false;
			}
		}

		return true;
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const begin_rendering_desc & desc) AZO_NOEXCEPT
	{
		if (!argument_is_usable(validator, desc.colors))
		{
			return false;
		}

		if (desc.timestamps != nullptr && !all_usable(validator, desc.timestamps->pool))
		{
			return false;
		}

		return desc.depthStencil == nullptr || argument_is_usable(validator, *desc.depthStencil);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const barrier_batch & batch) AZO_NOEXCEPT
	{
		return argument_is_usable(validator, batch.buffers) && argument_is_usable(validator, batch.textures);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const native_mutation_desc & desc) AZO_NOEXCEPT
	{
		return argument_is_usable(validator, desc.buffers) && argument_is_usable(validator, desc.textures);
	}

	[[nodiscard]] inline bool argument_is_usable(device_validator & validator, const sparse_bind_desc & desc) AZO_NOEXCEPT
	{
		return argument_is_usable(validator, desc.buffers) && argument_is_usable(validator, desc.textures) &&
			   argument_is_usable(validator, desc.timelineWaits) && argument_is_usable(validator, desc.timelineSignals);
	}

	template <auto Member>
	struct checked;

	template <class Block, class R, class... Args, R (*Block::*Member)(void *, Args...) AZO_NOEXCEPT>
	struct checked<Member>
	{
		static R call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self = static_cast<block_wrapper_of<Block> *>(impl);

			bool usable = true;
			((usable = usable && argument_is_usable(*self->validator, args)), ...);
			if (!usable)
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				return self->validator->template fail_value<R>(error, "an operation names a handle this device has already taken back");
			}

			return (inner_block<Block>(self)->*Member)(self->inner, args...);
		}
	};

	[[nodiscard]] inline bool on_its_recording_thread(wrapped_command_list * self) AZO_NOEXCEPT
	{
		return !self->checksThread || std::this_thread::get_id() == self->recordingThread;
	}

	[[nodiscard]] inline bool recorded_on_its_own_thread(wrapped_command_list * self, rhi::error * error) AZO_NOEXCEPT
	{
		return on_its_recording_thread(self) ? true : self->validator->fail(error, "a command recorded on a thread other than the one that began the list");
	}

	[[nodiscard]] inline bool recorded_into_an_open_list(wrapped_command_list * self, rhi::error * error) AZO_NOEXCEPT
	{
		return self->recording ? true : self->validator->fail(error, "a command recorded on a list that is not between begin and end");
	}

	[[nodiscard]] inline bool recorded_legally(wrapped_command_list * self, rhi::error * error) AZO_NOEXCEPT
	{
		return recorded_on_its_own_thread(self, error) && recorded_into_an_open_list(self, error);
	}

	template <auto Member>
	struct on_recording_thread;

	template <class Block, class R, class... Args, R (*Block::*Member)(void *, Args...) AZO_NOEXCEPT>
	struct on_recording_thread<Member>
	{
		static R call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);
			if (!recorded_on_its_own_thread(self, nullptr)) [[unlikely]]
			{
				return R();
			}

			return (inner_block<Block>(self)->*Member)(self->inner, args...);
		}
	};

	template <auto Member>
	struct recorded;

	template <class Block, class R, class... Args, R (*Block::*Member)(void *, Args...) AZO_NOEXCEPT>
	struct recorded<Member>
	{
		static R call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);
			if (!on_its_recording_thread(self) || !self->recording) [[unlikely]]
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				AZO_DISCARD(recorded_legally(self, error));
				return R{};
			}

			return (inner_block<Block>(self)->*Member)(self->inner, args...);
		}
	};

	template <auto Member>
	struct recorded_checked;

	template <class Block, class R, class... Args, R (*Block::*Member)(void *, Args...) AZO_NOEXCEPT>
	struct recorded_checked<Member>
	{
		static R call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);
			if (!on_its_recording_thread(self) || !self->recording) [[unlikely]]
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				AZO_DISCARD(recorded_legally(self, error));
				return R{};
			}

			return checked<Member>::call(impl, args...);
		}
	};

	template <bool ChecksThread, auto Member>
	using recorded_entry = std::conditional_t<ChecksThread, recorded<Member>, forward<Member>>;

	template <bool ChecksThread, auto Member>
	using recorded_checked_entry = std::conditional_t<ChecksThread, recorded_checked<Member>, checked<Member>>;

	[[nodiscard]] constexpr bool names_no_work(buffer_handle /*dst*/, std::uint64_t /*dstOffset*/, buffer_handle /*src*/, std::uint64_t /*srcOffset*/,
		const std::uint64_t size, rhi::error * /*error*/) AZO_NOEXCEPT
	{
		return size == 0;
	}

	template <class Dst, class Src, class Region>
		requires requires(const Region & region) { detail_rhi::is_empty(region); }
	[[nodiscard]] constexpr bool names_no_work(Dst /*dst*/, Src /*src*/, const std::span<const Region> regions, rhi::error * /*error*/) AZO_NOEXCEPT
	{
		return detail_rhi::is_empty(regions);
	}

	[[nodiscard]] constexpr bool names_no_work(texture_handle /*dst*/, texture_handle /*src*/, const std::span<const texture_blit> regions, filter /*filter*/,
		rhi::error * /*error*/) AZO_NOEXCEPT
	{
		return std::ranges::all_of(regions,
			[](const texture_blit & region)
			{
				const offset_3d & from = region.dstOffsets.front();
				const offset_3d & to   = region.dstOffsets.back();

				return from.x == to.x || from.y == to.y || from.z == to.z || detail_rhi::is_empty(region.srcSubresource) ||
					   detail_rhi::is_empty(region.dstSubresource);
			});
	}

	template <bool ChecksThread, auto Member, auto Usage = nullptr>
	struct outside_rendering;

	template <bool ChecksThread, class Block, class R, class... Args, R (*Block::*Member)(void *, Args...) AZO_NOEXCEPT, auto Usage>
	struct outside_rendering<ChecksThread, Member, Usage>
	{
		static R call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);
			if constexpr (ChecksThread)
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				if (!recorded_legally(self, error)) [[unlikely]]
				{
					return R{};
				}
			}

			if (self->validator->checks_state() && self->rendering) [[unlikely]]
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				return self->validator->fail_value<R>(
					error, "a transfer or dispatch recorded inside a rendering scope, which has to be recorded between passes");
			}

			if constexpr (!std::is_null_pointer_v<decltype(Usage)>)
			{
				bool live = true;
				((live = live && argument_is_live(*self->validator, args)), ...);
				if (live && self->validator->checks_state())
				{
					if (const char * refused = Usage(*self->validator, args...); refused != nullptr) [[unlikely]]
					{
						rhi::error * error = nullptr;
						((error = pick_error(error, args)), ...);
						return self->validator->fail_value<R>(error, refused);
					}
				}
			}

			if constexpr (requires { names_no_work(args...); })
			{
				const R recordedIt = recorded_checked_entry<ChecksThread, Member>::call(impl, args...);
				if (recordedIt && self->validator->checks_state() && names_no_work(args...))
				{
					self->validator->warn_of_empty_work();
				}

				return recordedIt;
			}
			else
			{
				return recorded_checked_entry<ChecksThread, Member>::call(impl, args...);
			}
		}
	};

	template <bool ChecksThread, auto Member>
	struct inside_rendering_with_graphics;

	template <bool ChecksThread, class Block, class R, class... Args, R (*Block::*Member)(void *, Args...) AZO_NOEXCEPT>
	struct inside_rendering_with_graphics<ChecksThread, Member>
	{
		static R call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);
			if constexpr (ChecksThread)
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				if (!recorded_legally(self, error)) [[unlikely]]
				{
					return R{};
				}
			}

			if (self->validator->checks_state())
			{
				if (!self->rendering) [[unlikely]]
				{
					rhi::error * error = nullptr;
					((error = pick_error(error, args)), ...);
					return self->validator->fail_value<R>(error, "a draw recorded outside a rendering scope");
				}

				if (!self->graphicsBound) [[unlikely]]
				{
					rhi::error * error = nullptr;
					((error = pick_error(error, args)), ...);
					return self->validator->fail_value<R>(error, "a draw recorded with no graphics pipeline bound");
				}
			}

			return recorded_checked_entry<ChecksThread, Member>::call(impl, args...);
		}
	};

	template <bool ChecksThread, auto Member>
	struct outside_rendering_with_compute;

	template <bool ChecksThread, class Block, class R, class... Args, R (*Block::*Member)(void *, Args...) AZO_NOEXCEPT>
	struct outside_rendering_with_compute<ChecksThread, Member>
	{
		static R call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);
			if constexpr (ChecksThread)
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				if (!recorded_legally(self, error)) [[unlikely]]
				{
					return R{};
				}
			}

			if (self->validator->checks_state() && !self->computeBound) [[unlikely]]
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				return self->validator->fail_value<R>(error, "a dispatch recorded with no compute pipeline bound");
			}

			return outside_rendering<ChecksThread, Member>::call(impl, args...);
		}
	};

	template <bool ChecksThread, auto Member>
	struct outside_rendering_with_ray_tracing;

	template <bool ChecksThread, class Block, class R, class... Args, R (*Block::*Member)(void *, Args...) AZO_NOEXCEPT>
	struct outside_rendering_with_ray_tracing<ChecksThread, Member>
	{
		static R call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self = static_cast<wrapped_command_list *>(impl);
			if constexpr (ChecksThread)
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				if (!recorded_legally(self, error)) [[unlikely]]
				{
					return R{};
				}
			}

			if (self->validator->checks_state() && !self->rayTracingBound) [[unlikely]]
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				return self->validator->fail_value<R>(error, "a trace recorded with no ray tracing pipeline bound");
			}

			return outside_rendering<ChecksThread, Member>::call(impl, args...);
		}
	};

	inline constexpr std::uint64_t UsageDeclared = 1ull << 63u;

	template <class T>
	[[nodiscard]] std::uint64_t pick_usage(const std::uint64_t found, const T & /*unused*/) AZO_NOEXCEPT
	{
		return found;
	}

	inline constexpr std::uint64_t ExtentsDeclared = 1ull << 62u;
	inline constexpr unsigned SizeShift			   = 32u;

	inline constexpr std::uint64_t SizeMax = 0x3fffffffull;

	static_assert((UsageDeclared & ExtentsDeclared) == 0, "the declared-usage and declared-extents flags share a bit, so each reads as the other");
	static_assert(((SizeMax << SizeShift) & (UsageDeclared | ExtentsDeclared)) == 0, "the buffer size field reaches the flags above it");

	[[nodiscard]] inline std::uint64_t pick_usage([[maybe_unused]] std::uint64_t found, const buffer_desc & desc) AZO_NOEXCEPT
	{
		const std::uint64_t usage = UsageDeclared | desc.usage.bits();

		if (desc.size == 0 || desc.size > SizeMax)
		{
			return usage;
		}

		return usage | ExtentsDeclared | (desc.size << SizeShift);
	}

	[[nodiscard]] inline std::uint64_t declared_size_from(const std::uint64_t detail) AZO_NOEXCEPT
	{
		return (detail & ExtentsDeclared) != 0 ? (detail >> SizeShift) & SizeMax : 0;
	}

	inline constexpr unsigned MipCountShift		 = 32u;
	inline constexpr unsigned LayerCountShift	 = 40u;
	inline constexpr unsigned AspectShift		 = 56u;
	inline constexpr std::uint64_t MipCountMax	 = 0xffull;
	inline constexpr std::uint64_t LayerCountMax = 0xffffull;
	inline constexpr std::uint64_t AspectMax	 = 0x3full;

	[[nodiscard]] inline std::uint64_t aspects_of_format(const rhi::format format) AZO_NOEXCEPT
	{
		if (plane_count_of(format) > 1)
		{
			const std::uint64_t planes = static_cast<std::uint64_t>(std::to_underlying(texture_aspect::ePlane0)) |
										 static_cast<std::uint64_t>(std::to_underlying(texture_aspect::ePlane1));
			return plane_count_of(format) > 2 ? planes | static_cast<std::uint64_t>(std::to_underlying(texture_aspect::ePlane2)) : planes;
		}

		if (is_depth_format(format))
		{
			const auto depth   = static_cast<std::uint64_t>(std::to_underlying(texture_aspect::eDepth));
			const bool stencil = format == format::eD24UNormS8UInt || format == format::eD32FloatS8UInt;
			return stencil ? depth | static_cast<std::uint64_t>(std::to_underlying(texture_aspect::eStencil)) : depth;
		}

		return static_cast<std::uint64_t>(std::to_underlying(texture_aspect::eColor));
	}

	[[nodiscard]] inline std::uint64_t pick_usage([[maybe_unused]] std::uint64_t found, const texture_desc & desc) AZO_NOEXCEPT
	{
		static_assert(std::numeric_limits<std::underlying_type_t<texture_usage>>::digits <= MipCountShift,
			"a texture usage bit reaches the mip count, so the two would overwrite each other");
		static_assert((AspectMax << AspectShift) < ExtentsDeclared, "the aspect field runs into the declared-extents and declared-usage flags above it");
		static_assert(AllAspects.bits() <= AspectMax, "an aspect enumerator reaches past the field, so it would be read as one of the flags above it");

		const std::uint64_t usage = UsageDeclared | desc.usage.bits();

		if (desc.mipLevels == 0 || desc.mipLevels > MipCountMax || desc.arrayLayers == 0 || desc.arrayLayers > LayerCountMax)
		{
			return usage;
		}

		return usage | ExtentsDeclared | (static_cast<std::uint64_t>(desc.mipLevels) << MipCountShift) |
			   (static_cast<std::uint64_t>(desc.arrayLayers) << LayerCountShift) | (aspects_of_format(desc.format) << AspectShift);
	}

	[[nodiscard]] inline std::uint64_t pick_usage(const std::uint64_t found, const placed_buffer_desc & desc) AZO_NOEXCEPT
	{
		return pick_usage(found, desc.buffer);
	}

	[[nodiscard]] inline std::uint64_t pick_usage(const std::uint64_t found, const placed_texture_desc & desc) AZO_NOEXCEPT
	{
		return pick_usage(found, desc.texture);
	}

	template <class T>
	[[nodiscard]] rhi::format pick_format(const rhi::format found, const T & /*unused*/) AZO_NOEXCEPT
	{
		return found;
	}

	[[nodiscard]] inline rhi::format pick_format([[maybe_unused]] const rhi::format found, const texture_desc & desc) AZO_NOEXCEPT
	{
		return desc.format;
	}

	[[nodiscard]] inline rhi::format pick_format(const rhi::format found, const placed_texture_desc & desc) AZO_NOEXCEPT
	{
		return pick_format(found, desc.texture);
	}

	struct declared_extents final
	{
		std::uint32_t mips	  = 0;
		std::uint32_t layers  = 0;
		std::uint32_t aspects = 0;
		std::uint64_t bytes	  = 0;
	};

	[[nodiscard]] inline declared_extents extents_from(const resource_type type, const std::uint64_t detail) AZO_NOEXCEPT
	{
		declared_extents extents{};

		if ((detail & ExtentsDeclared) == 0)
		{
			return extents;
		}

		if (type == resource_type::eBuffer)
		{
			extents.bytes = declared_size_from(detail);
			return extents;
		}

		extents.mips	= static_cast<std::uint32_t>((detail >> MipCountShift) & MipCountMax);
		extents.layers	= static_cast<std::uint32_t>((detail >> LayerCountShift) & LayerCountMax);
		extents.aspects = static_cast<std::uint32_t>((detail >> AspectShift) & AspectMax);

		return extents;
	}

	template <resource_type Type, auto Member>
	struct recording;

	template <resource_type Type, class Block, class Produced, class... Args, Produced (*Block::*Member)(void *, Args...) AZO_NOEXCEPT>
	struct recording<Type, Member>
	{
		static Produced call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self = static_cast<block_wrapper_of<Block> *>(impl);

			if (!all_usable(*self->validator, args...))
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				return self->validator->template fail_value<Produced>(error, "a create names a handle this device has already taken back");
			}

			const Produced handle = (inner_block<Block>(self)->*Member)(self->inner, args...);
			if (handle.is_valid())
			{
				const registered_handle registered
				{
					.type		= Type,
					.index		= handle.index,
					.generation = handle.generation,
				};
				if (self->validator->handles().record(registered))
				{
					std::uint64_t usage = 0;
					((usage = pick_usage(usage, args)), ...);
					if (usage != 0)
					{
						self->validator->handles().lookup(registered)->detail.store(usage, std::memory_order_relaxed);
					}

					rhi::format format = format::eUndefined;
					((format = pick_format(format, args)), ...);
					if (format != format::eUndefined)
					{
						self->validator->handles().lookup(registered)->format.store(std::to_underlying(format), std::memory_order_relaxed);
					}
				}
			}

			return handle;
		}
	};

	struct adopted_seed final
	{
		resource_state state{};
		queue_ownership ownership{};
		bool present = false;
	};

	template <class T>
	[[nodiscard]] adopted_seed pick_adopted_seed(adopted_seed found, const T & /*unused*/) AZO_NOEXCEPT
	{
		return found;
	}

	[[nodiscard]] inline adopted_seed pick_adopted_seed([[maybe_unused]] adopted_seed found, const adopted_buffer_desc & desc) AZO_NOEXCEPT
	{
		return adopted_seed{
			.state	   = desc.initialState,
			.ownership = desc.initialOwnership,
			.present   = true,
		};
	}

	[[nodiscard]] inline adopted_seed pick_adopted_seed([[maybe_unused]] adopted_seed found, const adopted_texture_desc & desc) AZO_NOEXCEPT
	{
		return adopted_seed{
			.state	   = desc.initialState,
			.ownership = desc.initialOwnership,
			.present   = true,
		};
	}

	template <resource_type Type, auto Member>
	struct recording_adopted;

	template <resource_type Type, class Block, class Produced, class... Args, Produced (*Block::*Member)(void *, Args...) AZO_NOEXCEPT>
	struct recording_adopted<Type, Member>
	{
		static Produced call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self = static_cast<block_wrapper_of<Block> *>(impl);
			if (!all_usable(*self->validator, args...))
			{
				rhi::error * error = nullptr;
				((error = pick_error(error, args)), ...);
				return self->validator->template fail_value<Produced>(error, "an adopt names a handle this device has already taken back");
			}

			const Produced handle = (inner_block<Block>(self)->*Member)(self->inner, args...);
			if (!handle.is_valid())
			{
				return handle;
			}

			const registered_handle registered
			{
				.type		= Type,
				.index		= handle.index,
				.generation = handle.generation,
			};
			if (!self->validator->handles().record(registered))
			{
				return handle;
			}

			adopted_seed seed{};
			((seed = pick_adopted_seed(seed, args)), ...);
			if (!seed.present)
			{
				return handle;
			}

			if (resource_record * record = self->validator->handles().lookup(registered))
			{
				record->use.store(seed.state.use.bits(), std::memory_order_relaxed);
				record->useKnown.store(true, std::memory_order_relaxed);

				if (seed.ownership.op == ownership_op::eRelease || seed.ownership.op == ownership_op::eAcquire)
				{
					record->owner.store(std::to_underlying(seed.ownership.counterpart), std::memory_order_relaxed);
					record->owned.store(true, std::memory_order_relaxed);
				}
			}

			return handle;
		}
	};

	template <resource_type Type, auto Member>
	struct vending;

	template <resource_type Type, class Block, class Produced, class... Args, Produced (*Block::*Member)(void *, Args...) AZO_NOEXCEPT>
	struct vending<Type, Member>
	{
		static Produced call(void * impl, Args... args) AZO_NOEXCEPT
		{
			auto * self			  = static_cast<block_wrapper_of<Block> *>(impl);
			const Produced handle = (inner_block<Block>(self)->*Member)(self->inner, args...);
			if (!handle.is_valid())
			{
				return handle;
			}

			const registered_handle registered
			{
				.type		= Type,
				.index		= handle.index,
				.generation = handle.generation,
			};
			if (self->validator->handles().lookup(registered) == nullptr)
			{
				AZO_DISCARD(self->validator->handles().record(registered));
			}

			return handle;
		}
	};

	[[nodiscard]] AZO_RHI_API void * wrap_device(void * deviceImpl, const device_desc & desc) AZO_NOEXCEPT;

	[[nodiscard]] AZO_RHI_API device_validator * validator_of(void * deviceImpl) AZO_NOEXCEPT;

} // namespace azo::rhi::validation
