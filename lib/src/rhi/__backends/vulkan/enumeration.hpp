#pragma once

#include "azoth/core/stl/vector.hpp"

#include <vulkan/vulkan.hpp>

#include <cstdint>
#include <utility>

namespace azo::rhi::vulkan
{
	template <class T, class Count = std::uint32_t, class Query>
	[[nodiscard]] vk::ResultValue<azo::vector<T>> enumerate(Query && query)
	{
		azo::vector<T> values;
		vk::Result status;
		do
		{
			Count count = 0;
			status		= query(&count, nullptr);
			if (status != vk::Result::eSuccess && status != vk::Result::eIncomplete)
			{
				return { status, std::move(values) };
			}

			values.resize(count);
			if (count == 0)
			{
				return { vk::Result::eSuccess, std::move(values) };
			}

			status = query(&count, values.data());
			if (status == vk::Result::eSuccess)
			{
				values.resize(count);
			}
		} while (status == vk::Result::eIncomplete);

		return { status, std::move(values) };
	}
} // namespace azo::rhi::vulkan
