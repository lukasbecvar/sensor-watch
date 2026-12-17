#include "sensorwatch/monitoring/monitor.h"
#include "sensorwatch/logging/logger.h"
#include <chrono>

namespace sensorwatch
{
	Monitor::Monitor(SensorManager& manager) : manager_(manager) {}
	Monitor::~Monitor()
	{
		stop();
	}

	void Monitor::start()
	{
		if (running_.exchange(true))
		{
			return;
		}
		Logger::instance().info("Monitor started");
		thread_ = std::thread(&Monitor::loop, this);
	}

	void Monitor::stop()
	{
		if (!running_.exchange(false))
		{
			if (thread_.joinable())
			{
				thread_.join();
			}
			return;
		}
		{
			std::lock_guard<std::mutex> lock(mu_);
		}
		cv_.notify_all();
		if (thread_.joinable())
		{
			thread_.join();
		}
		Logger::instance().info("Monitor stopped");
	}

	void Monitor::setIntervalMs(int ms)
	{
		if (ms < 100)
		{
			ms = 100;
		}
		if (ms > 600000)
		{
			ms = 600000;
		}
		intervalMs_.store(ms);
		cv_.notify_all();
	}

	int Monitor::intervalMs() const
	{
		return intervalMs_.load();
	}

	void Monitor::setPaused(bool p)
	{
		paused_.store(p);
		cv_.notify_all();
	}

	void Monitor::setHistoryWindowSeconds(int seconds)
	{
		historyWindowSec_.store(seconds);
	}

	int Monitor::historyWindowSeconds() const
	{
		return historyWindowSec_.load();
	}

	std::vector<HistorySample> Monitor::historyFor(const std::string& sensorId) const
	{
		std::lock_guard<std::mutex> lock(mu_);
		auto it = history_.find(sensorId);
		if (it == history_.end() || !it->second) return {};
		const int window = historyWindowSec_.load();
		if (window <= 0)
		{
			return it->second->allSamples(); // 0 = all time
		}
		return it->second->samples(std::chrono::seconds(window));
	}

	void Monitor::setOnUpdate(std::function<void()> cb)
	{
		std::lock_guard<std::mutex> lock(mu_);
		onUpdate_ = std::move(cb);
	}

	void Monitor::pollOnce()
	{
		manager_.poll();
		auto sensors = manager_.all();
		for (auto& s : sensors)
		{
			if (!s)
			{
				continue;
			}
			if (s->available())
			{
				std::lock_guard<std::mutex> lock(mu_);
				auto& hb = history_[s->id()];
				if (!hb)
				{
					hb = std::make_shared<HistoryBuffer>(7200); // enough for 1h @0.5s
				}
				hb->push(s->current());
			}
			if (alarms_)
			{
				try
				{
					alarms_->evaluate(s);
				} catch (...) {}
			}
		}

		std::function<void()> cb;
		{
			std::lock_guard<std::mutex> lock(mu_);
			cb = onUpdate_;
		}
		if (cb)
		{
			try
			{
				cb();
			} catch (...) {}
		}
	}

	void Monitor::loop()
	{
		pollOnce();
		while (running_.load())
		{
			int waitMs = intervalMs_.load();
			{
				std::unique_lock<std::mutex> lock(mu_);
				cv_.wait_for(lock, std::chrono::milliseconds(waitMs), [&]()
				{
					return !running_.load();
				});
			}
			if (!running_.load())
			{
				break;
			}
			if (paused_.load())
			{
				continue;
			}
			try
			{
				pollOnce();
			}
			catch (const std::exception& e)
			{
				Logger::instance().error(std::string("Monitor poll error: ") + e.what());
			}
			catch (...)
			{
				Logger::instance().error("Monitor poll unknown error");
			}
		}
	}
}
