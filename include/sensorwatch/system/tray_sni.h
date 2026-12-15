#pragma once
#include <string>
#include <functional>
#include <atomic>
#include <thread>
#include <mutex>

struct DBusConnection;

namespace sensorwatch
{
	class TraySNI
	{
		public:
			struct Callbacks
			{
				std::function<void()> onOpen;
				std::function<void()> onHide;
				std::function<void()> onToggleMonitoring;
				std::function<void()> onToggleAutostart;
				std::function<void()> onExit;
				std::function<bool()> isMonitoringEnabled;
				std::function<bool()> isAutostartEnabled;
				std::function<bool()> isWindowVisible;
			};
			TraySNI();
			~TraySNI();
			bool start(const Callbacks &cb);
			void stop();
			bool isRunning() const { return running_.load(); }
			void setTooltip(const std::string &title, const std::string &subtitle);

		private:
			void loop();
			void registerHost();
			void handleMessages();
			std::atomic<bool> running_{false};
			std::thread thread_;
			DBusConnection *conn_ = nullptr;
			std::string serviceName_;
			std::string objectPath_ = "/StatusNotifierItem";
			std::string menuPath_ = "/MenuBar";
			Callbacks cb_;
			mutable std::mutex mu_;
			std::string tooltipTitle_ = "SensorWatch";
			std::string tooltipSubtitle_ = "Hardware monitoring";
			uint32_t menuRevision_ = 1;
			bool registeredWatcher_ = false;
	};
}
