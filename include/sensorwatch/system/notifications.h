#pragma once
#include <string>

namespace sensorwatch
{
	class DBusClient;
	class NotificationService
	{
		public:
			explicit NotificationService(DBusClient* dbus = nullptr) : dbus_(dbus) {}
			virtual ~NotificationService() = default;
			void setDbus(DBusClient* d) { dbus_ = d; }
			void setEnabled(bool e) { enabled_ = e; }
			bool enabled() const { return enabled_; }
			virtual void notify(const std::string& title, const std::string& body, const std::string& urgency = "normal");

		private:
			DBusClient* dbus_ = nullptr;
			bool enabled_ = true;
	};
}
