#include "sensorwatch/monitoring/history.h"
#include <algorithm>

namespace sensorwatch
{
	HistoryBuffer::HistoryBuffer(size_t maxSamples, size_t maxLongTermSamples, std::chrono::seconds longTermBucket): maxSamples_(std::max<size_t>(1, maxSamples)),
		maxLongTerm_(std::max<size_t>(4, maxLongTermSamples)),
		bucketWidth_(std::max<std::chrono::seconds>(std::chrono::seconds(1), longTermBucket))
	{
		longTerm_.reserve(maxLongTerm_ + 1);
	}

	void HistoryBuffer::push(double valueC)
	{
		pushAt(Clock::now(), valueC);
	}

	void HistoryBuffer::pushAt(Clock::time_point t, double valueC)
	{
		std::lock_guard<std::mutex> lock(mu_);
		HistorySample s;
		s.t = t;
		s.valueC = valueC;
		data_.push_back(s);
		while (data_.size() > maxSamples_)
		{
			data_.pop_front();
		}

		if (bucketCount_ > 0 && (t - bucketStart_) >= bucketWidth_)
		{
			flushBucketLocked();
		}
		if (bucketCount_ == 0)
		{
			bucketStart_ = t;
		}
		bucketSum_ += valueC;
		bucketTimeSum_ += std::chrono::duration<double>(t - bucketStart_).count();
		++bucketCount_;
	}

	void HistoryBuffer::flushBucketLocked()
	{
		if (bucketCount_ == 0)
		{
			return;
		}
		const double n = static_cast<double>(bucketCount_);
		HistorySample s;
		s.t = bucketStart_ + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(bucketTimeSum_ / n));
		s.valueC = bucketSum_ / n;
		longTerm_.push_back(s);
		bucketSum_ = 0.0;
		bucketTimeSum_ = 0.0;
		bucketCount_ = 0;
		if (longTerm_.size() > maxLongTerm_)
		{
			compactLongTermLocked();
		}
	}

	void HistoryBuffer::compactLongTermLocked()
	{
		// merge pairs of neighbouring buckets -> half the points, double the bucket width
		std::vector<HistorySample> merged;
		merged.reserve(maxLongTerm_ + 1);
		size_t i = 0;
		for (; i + 1 < longTerm_.size(); i += 2)
		{
			const auto& a = longTerm_[i];
			const auto& b = longTerm_[i + 1];
			HistorySample m;
			m.t = a.t + (b.t - a.t) / 2;
			m.valueC = (a.valueC + b.valueC) / 2.0;
			merged.push_back(m);
		}
		if (i < longTerm_.size())
		{
			merged.push_back(longTerm_[i]);
		}
		longTerm_.swap(merged);
		bucketWidth_ *= 2.0;
	}

	std::vector<HistorySample> HistoryBuffer::samples(std::chrono::seconds window) const
	{
		std::lock_guard<std::mutex> lock(mu_);
		std::vector<HistorySample> out;
		if (data_.empty())
		{
			return out;
		}
		auto now = Clock::now();
		auto cutoff = now - window;
		out.reserve(data_.size());
		for (const auto& s : data_)
		{
			if (s.t >= cutoff) out.push_back(s);
		}
		return out;
	}

	std::vector<HistorySample> HistoryBuffer::allSamples() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		std::vector<HistorySample> out;
		if (data_.empty())
		{
			return out;
		}
		// raw data has the best resolution: only use long-term buckets older than it
		const auto rawStart = data_.front().t;
		out.reserve(longTerm_.size() + data_.size() + 1);
		for (const auto& s : longTerm_)
		{
			if (s.t < rawStart)
			{
				out.push_back(s);
			}
		}
		if (bucketCount_ > 0 && bucketStart_ < rawStart)
		{
			const double n = static_cast<double>(bucketCount_);
			HistorySample p;
			p.t = bucketStart_ + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(bucketTimeSum_ / n));
			p.valueC = bucketSum_ / n;
			if (p.t < rawStart && (out.empty() || p.t > out.back().t))
			{
				out.push_back(p);
			}
		}
		out.insert(out.end(), data_.begin(), data_.end());
		return out;
	}

	size_t HistoryBuffer::longTermSize() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return longTerm_.size();
	}

	std::chrono::duration<double> HistoryBuffer::longTermBucketWidth() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return bucketWidth_;
	}

	void HistoryBuffer::clear()
	{
		std::lock_guard<std::mutex> lock(mu_);
		data_.clear();
		longTerm_.clear();
		bucketSum_ = 0.0;
		bucketTimeSum_ = 0.0;
		bucketCount_ = 0;
	}
}
