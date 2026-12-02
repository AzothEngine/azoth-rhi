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

#include "shared/spread_gate.hpp"

#include <benchmark/benchmark.h>

#include <algorithm>
#include <string_view>
#include <vector>

namespace bench
{

	spread_gate::spread_gate(const std::string_view pairedCounter) : m_pairedCounter(pairedCounter) {}

	void spread_gate::ReportRuns(const std::vector<Run> & reports)
	{
		for (const Run & report : reports)
		{
			if (report.run_type != Run::RT_Aggregate || report.aggregate_name != "cv")
			{
				continue;
			}

			m_worstSpreadPercent = std::max(m_worstSpreadPercent, report.real_accumulated_time * 100.0);

			if (m_pairedCounter.empty())
			{
				continue;
			}

			for (const auto & [name, counter] : report.counters)
			{
				if (name == m_pairedCounter)
				{
					m_worstSpreadPercent = std::max(m_worstSpreadPercent, counter.value * 100.0);
				}
			}
		}

		ConsoleReporter::ReportRuns(reports);
	}

} // namespace bench
