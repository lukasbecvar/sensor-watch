#include "sensorwatch/system/notifications.h"
#include "sensorwatch/system/dbus_client.h"
#include "sensorwatch/logging/logger.h"

namespace sensorwatch
{
	void NotificationService::notify(const std::string& title, const std::string& body, const std::string& urgency)
	{
		if (!enabled_)
		{
			return;
		}
		if (dbus_ && dbus_->isConnected())
		{
			dbus_->sendNotification("SensorWatch", title, body, urgency, 5000);
		}
		else
		{
			Logger::instance().info("Notification (no DBus): " + title + " - " + body);
		}
	}
}
