#pragma once
#include <deque>
#include <vector>
#include <cstddef>
#include <mutex>
#include <chrono>

namespace sensorwatch
{
	struct HistorySample
	{
		std::chrono::steady_clock::time_point t;
		double valueC = 0.0;
	};

	class HistoryBuffer
	{
		public:
			explicit HistoryBuffer(size_t maxSamples = 7200); // at 0.5s that's 1h
			void push(double valueC);
			std::vector<HistorySample> samples(std::chrono::seconds window) const;
			void clear();
			size_t maxSamples() const { return maxSamples_; }

		private:
			mutable std::mutex mu_;
			std::deque<HistorySample> data_;
			size_t maxSamples_;
	};
}
