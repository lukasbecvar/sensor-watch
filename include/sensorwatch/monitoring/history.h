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
			using Clock = std::chrono::steady_clock;
			explicit HistoryBuffer(size_t maxSamples = 7200, size_t maxLongTermSamples = 2048, std::chrono::seconds longTermBucket = std::chrono::seconds(10));
			void push(double valueC);
			void pushAt(Clock::time_point t, double valueC);
			std::vector<HistorySample> samples(std::chrono::seconds window) const;
			std::vector<HistorySample> allSamples() const;
			void clear();
			size_t maxSamples() const { return maxSamples_; }
			size_t longTermSize() const;
			std::chrono::duration<double> longTermBucketWidth() const;

		private:
			void flushBucketLocked();
			void compactLongTermLocked();
			mutable std::mutex mu_;
			std::deque<HistorySample> data_;
			size_t maxSamples_;
			std::vector<HistorySample> longTerm_;
			size_t maxLongTerm_;
			std::chrono::duration<double> bucketWidth_;
			Clock::time_point bucketStart_{};
			double bucketSum_ = 0.0;
			double bucketTimeSum_ = 0.0; // seconds relative to bucketStart_
			size_t bucketCount_ = 0;
	};
}
