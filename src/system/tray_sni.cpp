#include "sensorwatch/system/tray_sni.h"
#include "sensorwatch/logging/logger.h"
#include <dbus/dbus.h>
#include <unistd.h>
#include <cstring>
#include <vector>
#include <algorithm>

namespace sensorwatch
{
	namespace
	{
		const char *SNI_INTERFACE = "org.kde.StatusNotifierItem";
		const char *MENU_INTERFACE = "com.canonical.dbusmenu";
		const char *WATCHER_NAME = "org.kde.StatusNotifierWatcher";
		const char *WATCHER_PATH = "/StatusNotifierWatcher";
		const char *WATCHER_IFACE = "org.kde.StatusNotifierWatcher";

		void appendString(DBusMessageIter *iter, const char *val)
		{
			dbus_message_iter_append_basic(iter, DBUS_TYPE_STRING, &val);
		}

		void appendVariantString(DBusMessageIter *iter, const char *value)
		{
			DBusMessageIter var;
			dbus_message_iter_open_container(iter, DBUS_TYPE_VARIANT, "s", &var);
			appendString(&var, value);
			dbus_message_iter_close_container(iter, &var);
		}

		void appendVariantBool(DBusMessageIter *iter, dbus_bool_t value)
		{
			DBusMessageIter var;
			dbus_message_iter_open_container(iter, DBUS_TYPE_VARIANT, "b", &var);
			dbus_message_iter_append_basic(&var, DBUS_TYPE_BOOLEAN, &value);
			dbus_message_iter_close_container(iter, &var);
		}

		void appendVariantInt32(DBusMessageIter *iter, dbus_int32_t value)
		{
			DBusMessageIter var;
			dbus_message_iter_open_container(iter, DBUS_TYPE_VARIANT, "i", &var);
			dbus_message_iter_append_basic(&var, DBUS_TYPE_INT32, &value);
			dbus_message_iter_close_container(iter, &var);
		}

		void appendVariantObjectPath(DBusMessageIter *iter, const char *path)
		{
			DBusMessageIter var;
			dbus_message_iter_open_container(iter, DBUS_TYPE_VARIANT, "o", &var);
			dbus_message_iter_append_basic(&var, DBUS_TYPE_OBJECT_PATH, &path);
			dbus_message_iter_close_container(iter, &var);
		}

		void addDictEntryString(DBusMessageIter *dict, const char *key, const char *value)
		{
			DBusMessageIter entry;
			dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
			appendString(&entry, key);
			appendVariantString(&entry, value);
			dbus_message_iter_close_container(dict, &entry);
		}

		void addDictEntryObjectPath(DBusMessageIter *dict, const char *key, const char *value)
		{
			DBusMessageIter entry;
			dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
			appendString(&entry, key);
			appendVariantObjectPath(&entry, value);
			dbus_message_iter_close_container(dict, &entry);
		}

		void addDictEntryBool(DBusMessageIter *dict, const char *key, dbus_bool_t value)
		{
			DBusMessageIter entry;
			dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
			appendString(&entry, key);
			appendVariantBool(&entry, value);
			dbus_message_iter_close_container(dict, &entry);
		}

		void addDictEntryInt32(DBusMessageIter *dict, const char *key, dbus_int32_t value)
		{
			DBusMessageIter entry;
			dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
			appendString(&entry, key);
			appendVariantInt32(&entry, value);
			dbus_message_iter_close_container(dict, &entry);
		}

		DBusHandlerResult handleIntrospect(DBusConnection *conn, DBusMessage *msg, const std::string &path)
		{
			if (!dbus_message_is_method_call(msg, "org.freedesktop.DBus.Introspectable", "Introspect"))
			{
				return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
			}
			std::string xml;
			if (path == "/StatusNotifierItem")
			{
				xml =
					"<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object Introspection 1.0//EN\" "
					"\"http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd\">"
					"<node>"
					"<interface name=\"org.freedesktop.DBus.Introspectable\">"
					"<method name=\"Introspect\"><arg name=\"xml_data\" type=\"s\" direction=\"out\"/></method>"
					"</interface>"
					"<interface name=\"org.freedesktop.DBus.Properties\">"
					"<method name=\"Get\"><arg name=\"interface_name\" type=\"s\" direction=\"in\"/><arg name=\"property_name\" type=\"s\" direction=\"in\"/><arg name=\"value\" type=\"v\" direction=\"out\"/></method>"
					"<method name=\"GetAll\"><arg name=\"interface_name\" type=\"s\" direction=\"in\"/><arg name=\"properties\" type=\"a{sv}\" direction=\"out\"/></method>"
					"</interface>"
					"<interface name=\"org.kde.StatusNotifierItem\">"
					"<method name=\"Activate\"><arg name=\"x\" type=\"i\" direction=\"in\"/><arg name=\"y\" type=\"i\" direction=\"in\"/></method>"
					"<method name=\"SecondaryActivate\"><arg name=\"x\" type=\"i\" direction=\"in\"/><arg name=\"y\" type=\"i\" direction=\"in\"/></method>"
					"<method name=\"ContextMenu\"><arg name=\"x\" type=\"i\" direction=\"in\"/><arg name=\"y\" type=\"i\" direction=\"in\"/></method>"
					"<method name=\"Scroll\"><arg name=\"delta\" type=\"i\" direction=\"in\"/><arg name=\"orientation\" type=\"s\" direction=\"in\"/></method>"
					"<property name=\"Category\" type=\"s\" access=\"read\"/>"
					"<property name=\"Id\" type=\"s\" access=\"read\"/>"
					"<property name=\"Title\" type=\"s\" access=\"read\"/>"
					"<property name=\"Status\" type=\"s\" access=\"read\"/>"
					"<property name=\"IconName\" type=\"s\" access=\"read\"/>"
					"<property name=\"ItemIsMenu\" type=\"b\" access=\"read\"/>"
					"<property name=\"Menu\" type=\"o\" access=\"read\"/>"
					"</interface>"
					"</node>";
			}
			else
			{
				xml =
					"<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object Introspection 1.0//EN\" "
					"\"http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd\">"
					"<node>"
					"<interface name=\"org.freedesktop.DBus.Introspectable\">"
					"<method name=\"Introspect\"><arg name=\"xml_data\" type=\"s\" direction=\"out\"/></method>"
					"</interface>"
					"<interface name=\"org.freedesktop.DBus.Properties\">"
					"<method name=\"Get\"><arg name=\"interface_name\" type=\"s\" direction=\"in\"/><arg name=\"property_name\" type=\"s\" direction=\"in\"/><arg name=\"value\" type=\"v\" direction=\"out\"/></method>"
					"<method name=\"GetAll\"><arg name=\"interface_name\" type=\"s\" direction=\"in\"/><arg name=\"properties\" type=\"a{sv}\" direction=\"out\"/></method>"
					"</interface>"
					"<interface name=\"com.canonical.dbusmenu\">"
					"<method name=\"GetLayout\">"
					"<arg name=\"parentId\" type=\"i\" direction=\"in\"/>"
					"<arg name=\"recursionDepth\" type=\"i\" direction=\"in\"/>"
					"<arg name=\"propertyNames\" type=\"as\" direction=\"in\"/>"
					"<arg name=\"revision\" type=\"u\" direction=\"out\"/>"
					"<arg name=\"layout\" type=\"(ia{sv}av)\" direction=\"out\"/></method>"
					"<method name=\"GetGroupProperties\"><arg name=\"ids\" type=\"ai\" direction=\"in\"/><arg name=\"propertyNames\" type=\"as\" direction=\"in\"/><arg name=\"properties\" type=\"a(ia{sv})\" direction=\"out\"/></method>"
					"<method name=\"Event\"><arg name=\"id\" type=\"i\" direction=\"in\"/><arg name=\"eventId\" type=\"s\" direction=\"in\"/><arg name=\"data\" type=\"v\" direction=\"in\"/><arg name=\"timestamp\" type=\"u\" direction=\"in\"/></method>"
					"<method name=\"AboutToShow\"><arg name=\"id\" type=\"i\" direction=\"in\"/><arg name=\"needUpdate\" type=\"b\" direction=\"out\"/></method>"
					"<property name=\"Version\" type=\"u\" access=\"read\"/>"
					"<property name=\"Status\" type=\"s\" access=\"read\"/>"
					"</interface>"
					"</node>";
			}
			DBusMessage *reply = dbus_message_new_method_return(msg);
			DBusMessageIter args;
			dbus_message_iter_init_append(reply, &args);
			const char *s = xml.c_str();
			dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &s);
			dbus_connection_send(conn, reply, nullptr);
			dbus_message_unref(reply);
			return DBUS_HANDLER_RESULT_HANDLED;
		}
	}

	TraySNI::TraySNI() = default;
	TraySNI::~TraySNI()
	{
		stop();
	}

	bool TraySNI::start(const Callbacks &cb)
	{
		if (running_.load())
		{
			return true;
		}
		cb_ = cb;
		running_ = true;
		thread_ = std::thread(&TraySNI::loop, this);
		return true;
	}

	void TraySNI::stop()
	{
		if (!running_.exchange(false))
		{
			if (thread_.joinable())
			{
				thread_.join();
			}
			return;
		}
		if (thread_.joinable())
		{
			thread_.join();
		}
	}

	void TraySNI::setTooltip(const std::string &title, const std::string &subtitle)
	{
		std::lock_guard<std::mutex> lock(mu_);
		tooltipTitle_ = title;
		tooltipSubtitle_ = subtitle;
	}

	void TraySNI::registerHost()
	{
		if (!conn_)
		{
			return;
		}
		DBusError err;
		dbus_error_init(&err);
		serviceName_ = "org.kde.StatusNotifierItem.sensorwatch" + std::to_string(getpid());
		const int ret = dbus_bus_request_name(conn_, serviceName_.c_str(), DBUS_NAME_FLAG_DO_NOT_QUEUE, &err);
		if (dbus_error_is_set(&err))
		{
			Logger::instance().warn(std::string("TraySNI: request_name failed: ") + (err.message ? err.message : ""));
			dbus_error_free(&err);
			return;
		}
		if (ret != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER && ret != DBUS_REQUEST_NAME_REPLY_ALREADY_OWNER)
		{
			Logger::instance().warn("TraySNI: could not own service name");
			return;
		}

		DBusMessage *msg = dbus_message_new_method_call(WATCHER_NAME, WATCHER_PATH, WATCHER_IFACE, "RegisterStatusNotifierItem");
		if (!msg)
		{
			return;
		}
		DBusMessageIter args;
		dbus_message_iter_init_append(msg, &args);
		const char *service = serviceName_.c_str();
		dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &service);
		dbus_connection_send(conn_, msg, nullptr);
		dbus_connection_flush(conn_);
		dbus_message_unref(msg);
		registeredWatcher_ = true;
		Logger::instance().info("TraySNI: registered StatusNotifierItem");
	}

	void TraySNI::loop()
	{
		DBusError err;
		dbus_error_init(&err);
		conn_ = dbus_bus_get(DBUS_BUS_SESSION, &err);
		if (dbus_error_is_set(&err) || !conn_)
		{
			Logger::instance().warn(std::string("TraySNI: cannot connect to session bus: ") + (err.message ? err.message : "unknown"));
			if (dbus_error_is_set(&err))
			{
				dbus_error_free(&err);
			}
			conn_ = nullptr;
			running_ = false;
			return;
		}
		dbus_connection_set_exit_on_disconnect(conn_, FALSE);
		registerHost();

		while (running_.load())
		{
			dbus_connection_read_write_dispatch(conn_, 100);
			handleMessages();
		}

		if (conn_)
		{
			dbus_connection_unref(conn_);
			conn_ = nullptr;
		}
	}

	void TraySNI::handleMessages()
	{
		if (!conn_)
		{
			return;
		}
		DBusMessage *msg = nullptr;
		while ((msg = dbus_connection_pop_message(conn_)) != nullptr)
		{
			if (dbus_message_is_method_call(msg, "org.freedesktop.DBus.Introspectable", "Introspect"))
			{
				const char *path = dbus_message_get_path(msg);
				handleIntrospect(conn_, msg, path ? path : "");
				dbus_message_unref(msg);
				continue;
			}

			if (dbus_message_is_method_call(msg, "org.freedesktop.DBus.Properties", "GetAll"))
			{
				const char *iface = "";
				DBusMessageIter args;
				if (dbus_message_iter_init(msg, &args) && dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_STRING)
				{
					dbus_message_iter_get_basic(&args, &iface);
				}
				DBusMessage *reply = dbus_message_new_method_return(msg);
				DBusMessageIter r;
				dbus_message_iter_init_append(reply, &r);
				DBusMessageIter dict;
				dbus_message_iter_open_container(&r, DBUS_TYPE_ARRAY, "{sv}", &dict);
				if (std::strcmp(iface, SNI_INTERFACE) == 0)
				{
					addDictEntryString(&dict, "Category", "ApplicationStatus");
					addDictEntryString(&dict, "Id", "sensorwatch");
					addDictEntryString(&dict, "Title", "SensorWatch");
					addDictEntryString(&dict, "Status", "Active");
					addDictEntryString(&dict, "IconName", "utilities-system-monitor");
					addDictEntryBool(&dict, "ItemIsMenu", FALSE);
					addDictEntryObjectPath(&dict, "Menu", menuPath_.c_str());
				}
				else if (std::strcmp(iface, MENU_INTERFACE) == 0)
				{
					DBusMessageIter entry;
					DBusMessageIter var;
					dbus_message_iter_open_container(&dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
					const char *key = "Version";
					appendString(&entry, key);
					dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "u", &var);
					const dbus_uint32_t ver = 3;
					dbus_message_iter_append_basic(&var, DBUS_TYPE_UINT32, &ver);
					dbus_message_iter_close_container(&entry, &var);
					dbus_message_iter_close_container(&dict, &entry);
					addDictEntryString(&dict, "Status", "normal");
				}
				dbus_message_iter_close_container(&r, &dict);
				dbus_connection_send(conn_, reply, nullptr);
				dbus_message_unref(reply);
				dbus_message_unref(msg);
				continue;
			}

			if (dbus_message_is_method_call(msg, "org.freedesktop.DBus.Properties", "Get"))
			{
				const char *iface = "";
				const char *prop = "";
				DBusMessageIter args;
				if (dbus_message_iter_init(msg, &args))
				{
					dbus_message_iter_get_basic(&args, &iface);
					dbus_message_iter_next(&args);
					dbus_message_iter_get_basic(&args, &prop);
				}
				DBusMessage *reply = dbus_message_new_method_return(msg);
				DBusMessageIter r;
				dbus_message_iter_init_append(reply, &r);
				if (std::strcmp(prop, "Menu") == 0)
				{
					appendVariantObjectPath(&r, menuPath_.c_str());
				}
				else if (std::strcmp(prop, "ItemIsMenu") == 0)
				{
					appendVariantBool(&r, FALSE);
				}
				else if (std::strcmp(prop, "IconName") == 0)
				{
					appendVariantString(&r, "utilities-system-monitor");
				}
				else if (std::strcmp(prop, "Title") == 0)
				{
					appendVariantString(&r, "SensorWatch");
				}
				else if (std::strcmp(prop, "Id") == 0)
				{
					appendVariantString(&r, "sensorwatch");
				}
				else if (std::strcmp(prop, "Category") == 0)
				{
					appendVariantString(&r, "ApplicationStatus");
				}
				else if (std::strcmp(prop, "Status") == 0)
				{
					appendVariantString(&r, "Active");
				}
				else if (std::strcmp(prop, "Version") == 0)
				{
					appendVariantInt32(&r, 3);
				}
				else
				{
					appendVariantString(&r, "");
				}
				dbus_connection_send(conn_, reply, nullptr);
				dbus_message_unref(reply);
				dbus_message_unref(msg);
				continue;
			}

			if (dbus_message_is_method_call(msg, SNI_INTERFACE, "Activate"))
			{
				if (cb_.onOpen)
				{
					cb_.onOpen();
				}
				DBusMessage *reply = dbus_message_new_method_return(msg);
				dbus_connection_send(conn_, reply, nullptr);
				dbus_message_unref(reply);
				dbus_message_unref(msg);
				continue;
			}

			// secondary activate / context menu: open menu-capable action by showing window most hosts call ContextMenu and then fetch dbusmenu layout; we return success and menu is available
			if (dbus_message_is_method_call(msg, SNI_INTERFACE, "SecondaryActivate") || dbus_message_is_method_call(msg, SNI_INTERFACE, "ContextMenu"))
			{
				DBusMessage *reply = dbus_message_new_method_return(msg);
				dbus_connection_send(conn_, reply, nullptr);
				dbus_message_unref(reply);
				dbus_message_unref(msg);
				continue;
			}

			if (dbus_message_is_method_call(msg, MENU_INTERFACE, "GetLayout"))
			{
				DBusMessage *reply = dbus_message_new_method_return(msg);
				DBusMessageIter r;
				dbus_message_iter_init_append(reply, &r);
				const dbus_uint32_t rev = menuRevision_;
				dbus_message_iter_append_basic(&r, DBUS_TYPE_UINT32, &rev);
				DBusMessageIter root;
				dbus_message_iter_open_container(&r, DBUS_TYPE_STRUCT, nullptr, &root);
				const dbus_int32_t rootId = 0;
				dbus_message_iter_append_basic(&root, DBUS_TYPE_INT32, &rootId);
				DBusMessageIter props;
				dbus_message_iter_open_container(&root, DBUS_TYPE_ARRAY, "{sv}", &props);
				addDictEntryString(&props, "children-display", "submenu");
				dbus_message_iter_close_container(&root, &props);
				DBusMessageIter children;
				dbus_message_iter_open_container(&root, DBUS_TYPE_ARRAY, "v", &children);

				auto addChild = [&](int id, const std::string &label, bool enabled, bool sep)
				{
					DBusMessageIter variant;
					dbus_message_iter_open_container(&children, DBUS_TYPE_VARIANT, "(ia{sv}av)", &variant);
					DBusMessageIter s;
					dbus_message_iter_open_container(&variant, DBUS_TYPE_STRUCT, nullptr, &s);
					const dbus_int32_t idv = id;
					dbus_message_iter_append_basic(&s, DBUS_TYPE_INT32, &idv);
					DBusMessageIter p;
					dbus_message_iter_open_container(&s, DBUS_TYPE_ARRAY, "{sv}", &p);
					if (sep)
					{
						addDictEntryString(&p, "type", "separator");
						addDictEntryBool(&p, "visible", TRUE);
					}
					else
					{
						addDictEntryString(&p, "label", label.c_str());
						addDictEntryBool(&p, "enabled", enabled ? TRUE : FALSE);
						addDictEntryBool(&p, "visible", TRUE);
					}
					dbus_message_iter_close_container(&s, &p);
					DBusMessageIter ch;
					dbus_message_iter_open_container(&s, DBUS_TYPE_ARRAY, "v", &ch);
					dbus_message_iter_close_container(&s, &ch);
					dbus_message_iter_close_container(&variant, &s);
					dbus_message_iter_close_container(&children, &variant);
				};

				const bool mon = cb_.isMonitoringEnabled ? cb_.isMonitoringEnabled() : true;
				const bool autostart = cb_.isAutostartEnabled ? cb_.isAutostartEnabled() : false;
				const bool visible = cb_.isWindowVisible ? cb_.isWindowVisible() : true;
				addChild(1, visible ? "Hide Dashboard" : "Open Dashboard", true, false);
				addChild(2, mon ? "Pause Monitoring" : "Resume Monitoring", true, false);
				addChild(3, autostart ? "Disable Start with System" : "Enable Start with System", true, false);
				addChild(100, "", true, true);
				addChild(99, "Exit SensorWatch", true, false);
				dbus_message_iter_close_container(&root, &children);
				dbus_message_iter_close_container(&r, &root);
				dbus_connection_send(conn_, reply, nullptr);
				dbus_message_unref(reply);
				dbus_message_unref(msg);
				continue;
			}

			if (dbus_message_is_method_call(msg, MENU_INTERFACE, "GetGroupProperties"))
			{
				DBusMessage *reply = dbus_message_new_method_return(msg);
				DBusMessageIter r;
				dbus_message_iter_init_append(reply, &r);
				DBusMessageIter arr;
				dbus_message_iter_open_container(&r, DBUS_TYPE_ARRAY, "(ia{sv})", &arr);
				dbus_message_iter_close_container(&r, &arr);
				dbus_connection_send(conn_, reply, nullptr);
				dbus_message_unref(reply);
				dbus_message_unref(msg);
				continue;
			}

			if (dbus_message_is_method_call(msg, MENU_INTERFACE, "AboutToShow"))
			{
				DBusMessage *reply = dbus_message_new_method_return(msg);
				DBusMessageIter r;
				dbus_message_iter_init_append(reply, &r);
				const dbus_bool_t need = TRUE;
				dbus_message_iter_append_basic(&r, DBUS_TYPE_BOOLEAN, &need);
				dbus_connection_send(conn_, reply, nullptr);
				dbus_message_unref(reply);
				dbus_message_unref(msg);
				continue;
			}

			if (dbus_message_is_method_call(msg, MENU_INTERFACE, "Event"))
			{
				dbus_int32_t id = 0;
				const char *eventId = "";
				DBusMessageIter args;
				if (dbus_message_iter_init(msg, &args))
				{
					dbus_message_iter_get_basic(&args, &id);
					dbus_message_iter_next(&args);
					dbus_message_iter_get_basic(&args, &eventId);
				}
				const std::string ev = eventId ? eventId : "";
				if (ev == "clicked")
				{
					if (id == 1)
					{
						const bool visible = cb_.isWindowVisible ? cb_.isWindowVisible() : true;
						if (visible)
						{
							if (cb_.onHide)
							{
								cb_.onHide();
							}
						}
						else
						{
							if (cb_.onOpen)
							{
								cb_.onOpen();
							}
						}
					}
					else if (id == 2 && cb_.onToggleMonitoring)
					{
						cb_.onToggleMonitoring();
					}
					else if (id == 3 && cb_.onToggleAutostart)
					{
						cb_.onToggleAutostart();
					}
					else if (id == 99 && cb_.onExit)
					{
						cb_.onExit();
					}
					menuRevision_++;
				}
				DBusMessage *reply = dbus_message_new_method_return(msg);
				dbus_connection_send(conn_, reply, nullptr);
				dbus_message_unref(reply);
				dbus_message_unref(msg);
				continue;
			}

			dbus_message_unref(msg);
		}
	}
}
