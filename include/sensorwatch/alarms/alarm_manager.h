#pragma once
#include "sensorwatch/sensors/sensor.h"
#include "sensorwatch/system/notifications.h"
#include <map>
#include <string>
#include <mutex>
#include <chrono>
#include <memory>
#include <vector>
#include <functional>

namespace sensorwatch
{
	enum class AlarmLevel
	{
		None,
		Warning,
		Critical
	};

	struct AlarmState
	{
		AlarmLevel level = AlarmLevel::None;
		std::chrono::steady_clock::time_point lastNotified{};
		bool active = false;
	};

	class AlarmManager
	{
		public:
			explicit AlarmManager(NotificationService* notifier = nullptr);
			void setNotifier(NotificationService* n) { notifier_ = n; }
			void setCooldownSeconds(int seconds) { cooldownSeconds_ = seconds; }
			int cooldownSeconds() const { return cooldownSeconds_; }
			void setEnabled(bool e) { enabled_ = e; }
			bool enabled() const { return enabled_; }
			void evaluate(const std::shared_ptr<Sensor>& sensor);
			AlarmLevel levelFor(const std::string& sensorId) const;
			struct AlarmEvent
			{
				std::string sensorId;
				std::string sensorName;
				AlarmLevel level = AlarmLevel::None;
				double valueC = 0.0;
				bool recovery = false;
			};
			std::vector<AlarmEvent> recentEvents(size_t max = 50) const;

		private:
			bool shouldNotify(const std::string& key, std::chrono::steady_clock::time_point now);
			NotificationService* notifier_ = nullptr;
			mutable std::mutex mu_;
			std::map<std::string, AlarmState> states_;
			std::vector<AlarmEvent> events_;
			int cooldownSeconds_ = 60;
			bool enabled_ = true;
	};
}
