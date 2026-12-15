#pragma once
#include "sensorwatch/sensors/sensor_manager.h"
#include "sensorwatch/monitoring/monitor.h"
#include "sensorwatch/config/config.h"
#include "sensorwatch/alarms/alarm_manager.h"
#include "sensorwatch/system/notifications.h"
#include "sensorwatch/system/dbus_client.h"
#include "sensorwatch/system/tray_sni.h"
#include "sensorwatch/system/autostart.h"
#include "sensorwatch/ui/renderer.h"
#include "sensorwatch/ui/widgets.h"
#include <SDL3/SDL.h>
#include <memory>
#include <string>
#include <vector>
#include <atomic>

namespace sensorwatch
{
	class App
	{
		public:
			App();
			~App();
			int run(int argc, char** argv);

		private:
			struct UiSensorRow
			{
				std::shared_ptr<Sensor> sensor;
				ui::Rect cardRect;
			};

		private:
			void initLoggingAndConfig();
			void initSensors();
			void initSystemIntegration();
			void handleEvent(const SDL_Event& e);
			void update(float dt);
			void render();
			void renderSidebar();
			void renderTopBar();
			void renderSensorList();
			void renderHistoryPanel();
			void renderSettingsPanel();
			void renderStatusBar();
			void onTrayOpen();
			void onTrayToggleMonitoring();
			void onTrayToggleAutostart();
			void onTrayExit();
			void toggleWindowVisible(bool show);
			void saveConfig();
			void applyConfigToRuntime();
			void rebuildVisibleList();
			float maxSensorScroll() const;
			void beginRenameSensor(const std::shared_ptr<Sensor>& sensor);
			void commitRenameSensor();
			void cancelRenameSensor();
			std::string formatTemp(double v) const;
			ui::Color statusColor(SensorStatus st) const;
			std::string statusText(SensorStatus st) const;
			AppConfig config_;
			std::string configPath_;
			std::string execPath_;
			SensorManager sensors_;
			std::unique_ptr<Monitor> monitor_;
			AlarmManager alarms_;
			DBusClient dbus_;
			NotificationService notifications_;
			TraySNI tray_;
			SDL_Window* window_ = nullptr;
			SDL_Renderer* sdlRenderer_ = nullptr;
			std::unique_ptr<ui::Renderer> renderer_;
			ui::Theme theme_;
			bool running_ = true;
			bool windowVisible_ = true;
			bool showSettings_ = false;
			bool monitoringEnabled_ = true;
			bool headless_ = false;
			bool startMinimized_ = false;
			SensorCategory selectedCategory_ = SensorCategory::CPU;
			bool showAll_ = true;
			float scrollY_ = 0.0f;
			float contentHeight_ = 0.0f;
			int windowW_ = 1180;
			int windowH_ = 760;
			std::string selectedSensorId_;
			bool renamingSensor_ = false;
			std::string renameSensorId_;
			std::string renameBuffer_;
			int historyWindowSec_ = 900;
			float mouseX_ = 0.0f;
			float mouseY_ = 0.0f;
			bool mouseDown_ = false;
			std::vector<UiSensorRow> visibleRows_;
			std::string statusMessage_;
			std::chrono::steady_clock::time_point statusMessageTime_{};
			std::string showTriggerPath_;
			std::chrono::steady_clock::time_point lastTriggerCheck_{};
	};
}
