#pragma once
#include <string>
#include <cstdint>

struct DBusConnection;

namespace sensorwatch
{
	class DBusClient
	{
		public:
			DBusClient();
			~DBusClient();
			bool connectSession();
			void disconnect();
			bool isConnected() const;
			DBusConnection* raw() { return conn_; }
			void pump(int timeoutMs = 0);
			bool sendNotification(const std::string& appName, const std::string& title, const std::string& body, const std::string& urgency = "normal", int timeoutMs = 5000);
			bool requestName(const std::string& name);
			std::string lastError() const { return lastError_; }

		private:
			DBusConnection* conn_ = nullptr;
			std::string lastError_;
	};
}
