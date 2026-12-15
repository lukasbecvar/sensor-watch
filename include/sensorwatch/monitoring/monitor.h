#pragma once
#include "sensorwatch/sensors/sensor_manager.h"
#include "sensorwatch/monitoring/history.h"
#include "sensorwatch/alarms/alarm_manager.h"
#include <atomic>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <map>
#include <memory>
#include <functional>

namespace sensorwatch
{
	class Monitor
	{
		public:
			explicit Monitor(SensorManager& manager);
			~Monitor();
			void start();
			void stop();
			bool running() const { return running_.load(); }
			void setIntervalMs(int ms);
			int intervalMs() const;
			void setPaused(bool p);
			bool paused() const { return paused_.load(); }
			void setHistoryWindowSeconds(int seconds);
			int historyWindowSeconds() const;
			std::vector<HistorySample> historyFor(const std::string& sensorId) const;
			void setAlarmManager(AlarmManager* alarms) { alarms_ = alarms; }
			void setOnUpdate(std::function<void()> cb);

		private:
			void loop();
			void pollOnce();
			SensorManager& manager_;
			AlarmManager* alarms_ = nullptr;
			std::atomic<bool> running_{false};
			std::atomic<bool> paused_{false};
			std::atomic<int> intervalMs_{2000};
			std::atomic<int> historyWindowSec_{900};
			std::thread thread_;
			mutable std::mutex mu_;
			std::condition_variable cv_;
			std::map<std::string, std::shared_ptr<HistoryBuffer>> history_;
			std::function<void()> onUpdate_;
	};
}
