#include "sensorwatch/monitoring/history.h"

namespace sensorwatch
{
	HistoryBuffer::HistoryBuffer(size_t maxSamples): maxSamples_(maxSamples) {}

	void HistoryBuffer::push(double valueC)
	{
		std::lock_guard<std::mutex> lock(mu_);
		HistorySample s;
		s.t = std::chrono::steady_clock::now();
		s.valueC = valueC;
		data_.push_back(s);
		while (data_.size() > maxSamples_) data_.pop_front();
	}

	std::vector<HistorySample> HistoryBuffer::samples(std::chrono::seconds window) const
	{
		std::lock_guard<std::mutex> lock(mu_);
		std::vector<HistorySample> out;
		if (data_.empty())
		{
			return out;
		}
		auto now = std::chrono::steady_clock::now();
		auto cutoff = now - window;
		out.reserve(data_.size());
		for (const auto& s : data_)
		{
			if (s.t >= cutoff) out.push_back(s);
		}
		return out;
	}

	void HistoryBuffer::clear()
	{
		std::lock_guard<std::mutex> lock(mu_);
		data_.clear();
	}
}
