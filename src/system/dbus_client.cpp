#include "sensorwatch/system/dbus_client.h"
#include "sensorwatch/logging/logger.h"
#include <dbus/dbus.h>
#include <cstdlib>

namespace sensorwatch
{
	DBusClient::DBusClient() = default;
	DBusClient::~DBusClient()
	{
		disconnect();
	}

	bool DBusClient::connectSession()
	{
		if (conn_)
		{
			return true;
		}
		DBusError err;
		dbus_error_init(&err);
		conn_ = dbus_bus_get(DBUS_BUS_SESSION, &err);
		if (dbus_error_is_set(&err))
		{
			lastError_ = err.message ? err.message : "dbus error";
			Logger::instance().warn(std::string("DBus connect failed: ") + lastError_);
			dbus_error_free(&err);
			conn_ = nullptr;
			return false;
		}
		if (!conn_)
		{
			lastError_ = "dbus_bus_get returned null";
			return false;
		}
		dbus_connection_set_exit_on_disconnect(conn_, FALSE);
		Logger::instance().info("DBus session connected");
		return true;
	}

	void DBusClient::disconnect()
	{
		if (conn_)
		{
			dbus_connection_unref(conn_);
			conn_ = nullptr;
		}
	}

	bool DBusClient::isConnected() const
	{
		return conn_ != nullptr;
	}

	void DBusClient::pump(int timeoutMs)
	{
		if (!conn_)
		{
			return;
		}
		dbus_connection_read_write(conn_, timeoutMs);
		while (dbus_connection_dispatch(conn_) == DBUS_DISPATCH_DATA_REMAINS) {}
	}

	bool DBusClient::requestName(const std::string& name)
	{
		if (!conn_)
		{
			return false;
		}
		DBusError err;
		dbus_error_init(&err);
		int ret = dbus_bus_request_name(conn_, name.c_str(), DBUS_NAME_FLAG_DO_NOT_QUEUE, &err);
		if (dbus_error_is_set(&err))
		{
			lastError_ = err.message ? err.message : "request name error";
			Logger::instance().warn("DBus requestName failed: " + lastError_);
			dbus_error_free(&err);
			return false;
		}
		if (ret == DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER || ret == DBUS_REQUEST_NAME_REPLY_ALREADY_OWNER)
		{
			return true;
		}
		lastError_ = "name already owned";
		return false;
	}

	bool DBusClient::sendNotification(const std::string& appName, const std::string& title, const std::string& body, const std::string& urgency, int timeoutMs)
	{
		if (!conn_)
		{
			return false;
		}

		DBusMessage* msg = dbus_message_new_method_call("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications", "Notify");
		
		if (!msg)
		{
			return false;
		}

		DBusMessageIter args;
		dbus_message_iter_init_append(msg, &args);
		const char* app = appName.c_str();
		dbus_uint32_t replaces = 0;
		const char* icon = "sensorwatch";
		const char* summary = title.c_str();
		const char* b = body.c_str();

		if (!dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &app))
		{
			dbus_message_unref(msg); return false;
		}
		if (!dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &replaces))
		{
			dbus_message_unref(msg); return false;
		}
		if (!dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &icon))
		{
			dbus_message_unref(msg); return false;
		}
		if (!dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &summary))
		{
			dbus_message_unref(msg); return false;
		}
		if (!dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &b))
		{
			dbus_message_unref(msg); return false;
		}

		// actions (empty array of strings)
		DBusMessageIter actionsIter;
		if (!dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "s", &actionsIter))
		{
			dbus_message_unref(msg); return false;
		}
		if (!dbus_message_iter_close_container(&args, &actionsIter))
		{
			dbus_message_unref(msg); return false;
		}

		// hints (a{sv})
		DBusMessageIter hintsIter;
		if (!dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}", &hintsIter))
		{
			dbus_message_unref(msg); return false;
		}
		{
			// urgency hint
			DBusMessageIter dictEntry;
			dbus_message_iter_open_container(&hintsIter, DBUS_TYPE_DICT_ENTRY, nullptr, &dictEntry);
			const char* key = "urgency";
			dbus_message_iter_append_basic(&dictEntry, DBUS_TYPE_STRING, &key);
			DBusMessageIter variant;
			dbus_message_iter_open_container(&dictEntry, DBUS_TYPE_VARIANT, "y", &variant);
			unsigned char level = 1; // normal
			if (urgency == "low")
			{
				level = 0;
			}
			else if (urgency == "critical")
			{
				level = 2;
			}
			dbus_message_iter_append_basic(&variant, DBUS_TYPE_BYTE, &level);
			dbus_message_iter_close_container(&dictEntry, &variant);
			dbus_message_iter_close_container(&hintsIter, &dictEntry);
		}
		if (!dbus_message_iter_close_container(&args, &hintsIter))
		{
			dbus_message_unref(msg); return false;
		}

		dbus_int32_t expire = timeoutMs;
		if (!dbus_message_iter_append_basic(&args, DBUS_TYPE_INT32, &expire))
		{
			dbus_message_unref(msg); return false;
		}

		dbus_bool_t ok = dbus_connection_send(conn_, msg, nullptr);
		dbus_connection_flush(conn_);
		dbus_message_unref(msg);
		if (!ok)
		{
			Logger::instance().warn("DBus: failed to send notification");
			return false;
		}
		return true;
	}
}
