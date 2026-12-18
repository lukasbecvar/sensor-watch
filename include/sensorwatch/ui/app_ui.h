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
#include <functional>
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
			struct HitRegion
			{
				ui::Rect rect;
				std::function<void(const SDL_MouseButtonEvent&)> onClick;
				bool pointer = true; // show a hand cursor on hover
			};

		private:
			void initLoggingAndConfig();
			void initSensors();
			void initSystemIntegration();
			void handleEvent(const SDL_Event& e);
			void update(float dt);
			void render();
			void renderTitleBar();
			void renderSidebar();
			void renderHeader();
			void renderSensorList();
			void renderDetailsColumn();
			void renderSettingsPanel();
			void renderStatusBar();
			void renderWindowFrame();
			void onTrayOpen();
			void onTrayToggleMonitoring();
			void onTrayToggleAutostart();
			void onTrayExit();
			void toggleWindowVisible(bool show);
			void toggleMaximized();
			void setMonitoringEnabled(bool enabled);
			void setHistoryWindow(int seconds);
			void refreshSensors();
			void requestClose();
			void saveConfig();
			void applyConfigToRuntime();
			void applyWarningThreshold();
			void setWarningTemp(double c);
			void rebuildVisibleList();
			std::vector<std::shared_ptr<Sensor>> listedSensors() const;
			void beginRenameSensor(const std::shared_ptr<Sensor>& sensor);
			void commitRenameSensor();
			void cancelRenameSensor();
			void setStatusMessage(const std::string& msg);
			void addHit(const ui::Rect& rect, std::function<void(const SDL_MouseButtonEvent&)> onClick, bool pointer = true);
			bool hovered(const ui::Rect& rect) const;
			void updateCursor();
			std::string formatTemp(double v) const;
			std::string formatInterval(int ms) const;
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
			SDL_Cursor* cursorDefault_ = nullptr;
			SDL_Cursor* cursorPointer_ = nullptr;
			bool pointerCursor_ = false;
			std::unique_ptr<ui::Renderer> renderer_;
			ui::Theme theme_;
			bool running_ = true;
			bool windowVisible_ = true;
			bool maximized_ = false;
			bool showSettings_ = false;
			bool monitoringEnabled_ = true;
			bool headless_ = false;
			bool startMinimized_ = false;
			SensorCategory selectedCategory_ = SensorCategory::CPU;
			bool showAll_ = true;
			float scrollY_ = 0.0f;
			float maxScroll_ = 0.0f;
			ui::Rect listViewport_{};
			float settingsScrollY_ = 0.0f;
			float settingsMaxScroll_ = 0.0f;
			ui::Rect settingsListViewport_{};
			int windowW_ = 1240;
			int windowH_ = 800;
			std::string selectedSensorId_;
			bool renamingSensor_ = false;
			std::string renameSensorId_;
			std::string renameBuffer_;
			int historyWindowSec_ = 900; // 0 = all time
			float mouseX_ = -1.0f;
			float mouseY_ = -1.0f;
			bool mouseDown_ = false;
			bool hoverBlocked_ = false;
			bool hitClipActive_ = false;
			ui::Rect hitClip_{};
			std::vector<HitRegion> hits_;
			std::string statusMessage_;
			std::chrono::steady_clock::time_point statusMessageTime_{};
			std::string showTriggerPath_;
			std::chrono::steady_clock::time_point lastTriggerCheck_{};
	};
}
