#include "sensorwatch/ui/app_ui.h"
#include "sensorwatch/ui/chart.h"
#include "sensorwatch/logging/logger.h"
#include "sensorwatch/sensors/hwmon_provider.h"
#include "sensorwatch/sensors/thermal_provider.h"
#include "sensorwatch/sensors/nvml_provider.h"
#include "sensorwatch/sensors/storage_provider.h"
#include "sensorwatch/system/single_instance.h"
#include "sensorwatch/system/dbus_client.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <cmath>
#include <thread>
#include <iostream>
#include <csignal>
#include <cctype>
#include <tuple>

namespace sensorwatch
{
	namespace fs = std::filesystem;
	namespace
	{
		constexpr float kTitleH = 44.0f;
		constexpr float kSidebarW = 224.0f;
		constexpr float kSidebarCompactW = 180.0f;
		constexpr int kCompactBelowW = 1200; // narrower windows use the compact sidebar
		constexpr float kHeaderH = 68.0f;
		constexpr float kStatusH = 28.0f;
		constexpr float kPad = 20.0f;
		constexpr float kWinBtnW = 46.0f;
		constexpr int kMinWindowW = 760;
		constexpr int kMinWindowH = 640;

		struct HistoryRange
		{
			const char* label;
			int seconds; // 0 = all time
		};
		constexpr HistoryRange kHistoryRanges[] = {
			{"5m", 300}, {"15m", 900}, {"30m", 1800}, {"1h", 3600}, {"3h", 10800}, {"12h", 43200}, {"All", 0},
		};
		constexpr int kIntervals[] = {500, 1000, 2000, 5000, 10000};

		struct CategoryItem
		{
			const char* name;
			SensorCategory cat;
			bool all;
		};
		const CategoryItem kCategories[] = {
			{"Overview", SensorCategory::Other, true},
			{"CPU", SensorCategory::CPU, false},
			{"GPU", SensorCategory::GPU, false},
			{"Storage", SensorCategory::Storage, false},
			{"Motherboard", SensorCategory::Motherboard, false},
			{"Other Sensors", SensorCategory::Other, false},
		};

		struct Layout
		{
			ui::Rect list;
			ui::Rect chart;
			ui::Rect info;
		};

		float sidebarWidth(int windowW)
		{
			return windowW < kCompactBelowW ? kSidebarCompactW : kSidebarW;
		}

		Layout computeLayout(int windowW, int windowH)
		{
			const float x0 = sidebarWidth(windowW) + kPad;
			const float y0 = kTitleH + kHeaderH;
			const float right = static_cast<float>(windowW) - kPad;
			const float bottom = static_cast<float>(windowH) - kStatusH - 16.0f;
			const float contentW = right - x0;
			constexpr float kGap = 14.0f;
			constexpr float kDetailsH = 330.0f; // room for all detail rows
			Layout l;

			if (contentW >= 640.0f)
			{
				// two columns: sensor list | chart + details
				const float rightW = std::clamp(contentW * 0.46f, 320.0f, 600.0f);
				l.list = ui::Rect{x0, y0, contentW - rightW - 18.0f, bottom - y0};
				const float detailsX = right - rightW;
				const float chartH = std::max(260.0f, (bottom - y0) - kDetailsH - kGap);
				l.chart = ui::Rect{detailsX, y0, rightW, chartH};
				l.info = ui::Rect{detailsX, y0 + chartH + kGap, rightW, bottom - (y0 + chartH + kGap)};
				return l;
			}

			// narrow window: stack list above chart (+ details when there is room)
			const float availH = bottom - y0;
			const float listH = std::clamp(availH * 0.42f, 170.0f, 420.0f);
			l.list = ui::Rect{x0, y0, contentW, listH};
			const float chartY = y0 + listH + kGap;
			const float restH = bottom - chartY;
			if (restH >= 260.0f + kGap + 180.0f)
			{
				const float chartH = std::max(260.0f, restH - kDetailsH - kGap);
				l.chart = ui::Rect{x0, chartY, contentW, chartH};
				l.info = ui::Rect{x0, chartY + chartH + kGap, contentW, bottom - (chartY + chartH + kGap)};
			}
			else
			{
				l.chart = ui::Rect{x0, chartY, contentW, std::max(0.0f, restH)};
				l.info = ui::Rect{x0, bottom, contentW, 0.0f};
			}
			return l;
		}

		const char* categoryShort(SensorCategory c)
		{
			switch (c)
			{
				case SensorCategory::CPU: return "CPU";
				case SensorCategory::GPU: return "GPU";
				case SensorCategory::Storage: return "SSD";
				case SensorCategory::Motherboard: return "MB";
				case SensorCategory::Other: return "SYS";
			}
			return "SYS";
		}

		std::string historyLabel(int seconds)
		{
			if (seconds <= 0)
			{
				return "all time";
			}
			if (seconds % 3600 == 0)
			{
				return std::to_string(seconds / 3600) + "h";
			}
			return std::to_string(seconds / 60) + "m";
		}

		std::string fitText(const ui::Renderer& r, std::string text, float maxW, float sizePx)
		{
			if (maxW <= 0.0f)
			{
				return std::string{};
			}
			if (r.textWidth(text, sizePx) <= maxW)
			{
				return text;
			}
			const std::string ellipsis = "...";
			if (r.textWidth(ellipsis, sizePx) > maxW)
			{
				return std::string{};
			}
			while (!text.empty())
			{
				while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80)
				{
					text.pop_back();
				}
				if (!text.empty())
				{
					text.pop_back();
				}
				if (r.textWidth(text + ellipsis, sizePx) <= maxW)
				{
					return text + ellipsis;
				}
			}
			return ellipsis;
		}

		void popUtf8Char(std::string& s)
		{
			while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80)
			{
				s.pop_back();
			}
			if (!s.empty())
			{
				s.pop_back();
			}
		}

		std::string trimCopy(const std::string& s)
		{
			std::size_t start = 0;
			while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n'))
			{
				++start;
			}
			std::size_t end = s.size();
			while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n'))
			{
				--end;
			}
			return s.substr(start, end - start);
		}

		float metaLineWidth(const ui::Renderer& r, const std::vector<std::pair<std::string, ui::Color>>& parts, float size)
		{
			float w = 0.0f;
			for (std::size_t i = 0; i < parts.size(); ++i)
			{
				w += r.textWidth(parts[i].first, size) + (i > 0 ? 14.0f : 0.0f);
			}
			return w;
		}

		float drawMetaLine(ui::Renderer& r, float x, float baseline, const std::vector<std::pair<std::string, ui::Color>>& parts, const ui::Color& sepColor, float size)
		{
			const float top = baseline - r.textAscent(size);
			for (std::size_t i = 0; i < parts.size(); ++i)
			{
				if (i > 0)
				{
					r.fillCircle(x + 7.0f, baseline - r.textAscent(size) * 0.38f, 1.5f, sepColor);
					x += 14.0f;
				}
				r.drawText(parts[i].first, x, top, parts[i].second, size);
				x += r.textWidth(parts[i].first, size);
			}
			return x;
		}
	}

	App::App() : alarms_(&notifications_), notifications_(&dbus_) {}
	App::~App()
	{
		if (monitor_)
		{
			monitor_->stop();
		}
		tray_.stop();
		saveConfig();
		if (cursorPointer_)
		{
			SDL_DestroyCursor(cursorPointer_);
		}
		if (cursorDefault_)
		{
			SDL_DestroyCursor(cursorDefault_);
		}
		if (sdlRenderer_)
		{
			SDL_DestroyRenderer(sdlRenderer_);
		}
		if (window_)
		{
			SDL_DestroyWindow(window_);
		}
		SDL_Quit();
		if (!configPath_.empty())
		{
			Logger::instance().info("SensorWatch exited");
			Logger::instance().flush();
		}
	}

	static std::string exePathFallback(const char* argv0)
	{
		try
		{
			return fs::canonical("/proc/self/exe").string();
		}
		catch (...)
		{
			if (argv0)
			{
				return std::string(argv0);
			}
			return "sensorwatch";
		}
	}

	void App::initLoggingAndConfig()
	{
		configPath_ = Config::defaultPath();
		config_ = Config::load(configPath_);
		std::string logDir = Config::xdgDataDir() + "/logs";
		Logger::instance().init(logDir, Logger::parseLevel(config_.logLevel), config_.logMaxBytes, config_.logMaxFiles);
		Logger::instance().info("SensorWatch starting v" SENSORWATCH_VERSION);
		Logger::instance().info("Config path: " + configPath_);
	}

	void App::initSensors()
	{
		sensors_.addProvider(std::make_unique<HwmonProvider>());
		sensors_.addProvider(std::make_unique<NvmlProvider>());
		sensors_.addProvider(std::make_unique<StorageProvider>());
		sensors_.addProvider(std::make_unique<ThermalZoneProvider>());
		sensors_.discover();
		sensors_.applyConfigs(config_.sensors);
		applyWarningThreshold();
		monitor_ = std::make_unique<Monitor>(sensors_);
		monitor_->setIntervalMs(config_.refreshIntervalMs);
		historyWindowSec_ = config_.historyMinutesDefault * 60;
		monitor_->setHistoryWindowSeconds(historyWindowSec_);
		monitor_->setAlarmManager(&alarms_);
		monitor_->start();
	}

	void App::initSystemIntegration()
	{
		dbus_.connectSession();
		notifications_.setDbus(&dbus_);
		notifications_.setEnabled(config_.enableNotifications);
		alarms_.setCooldownSeconds(config_.alarmCooldownSeconds);
		alarms_.setEnabled(true);

		if (config_.showTray)
		{
			TraySNI::Callbacks cb;
			cb.onOpen = [this]() { onTrayOpen(); };
			cb.onHide = [this]() { SDL_Event e{}; e.type = SDL_EVENT_USER; e.user.code = 5; SDL_PushEvent(&e); };
			cb.onToggleMonitoring = [this]() { onTrayToggleMonitoring(); };
			cb.onToggleAutostart = [this]() { onTrayToggleAutostart(); };
			cb.onExit = [this]() { onTrayExit(); };
			cb.isMonitoringEnabled = [this]() { return monitoringEnabled_; };
			cb.isAutostartEnabled = []() { return Autostart::isEnabled(); };
			cb.isWindowVisible = [this]() { return windowVisible_; };
			tray_.start(cb);
		}

		// sync autostart with config
		if (config_.startWithSystem)
		{
			if (!Autostart::isEnabled())
			{
				Autostart::enable(execPath_);
			}
		} else {}
	}

	void App::toggleWindowVisible(bool show)
	{
		if (!window_)
		{
			return;
		}
		if (show)
		{
			SDL_ShowWindow(window_);
			SDL_RaiseWindow(window_);
			windowVisible_ = true;
		}
		else
		{
			cancelRenameSensor();
			SDL_HideWindow(window_);
			windowVisible_ = false;
		}
	}

	void App::toggleMaximized()
	{
		if (!window_)
		{
			return;
		}
		if (SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED)
		{
			SDL_RestoreWindow(window_);
		}
		else
		{
			SDL_MaximizeWindow(window_);
		}
	}

	void App::requestClose()
	{
		if (config_.showTray)
		{
			toggleWindowVisible(false);
			Logger::instance().info("Window hidden to tray");
		}
		else
		{
			running_ = false;
		}
	}

	void App::setMonitoringEnabled(bool enabled)
	{
		monitoringEnabled_ = enabled;
		if (monitor_)
		{
			monitor_->setPaused(!monitoringEnabled_);
		}
		setStatusMessage(monitoringEnabled_ ? "Monitoring enabled" : "Monitoring paused");
	}

	void App::setHistoryWindow(int seconds)
	{
		historyWindowSec_ = seconds;
		if (monitor_)
		{
			monitor_->setHistoryWindowSeconds(historyWindowSec_);
		}
		config_.historyMinutesDefault = seconds / 60;
		saveConfig();
	}

	void App::refreshSensors()
	{
		cancelRenameSensor();
		sensors_.discover();
		sensors_.applyConfigs(config_.sensors);
		applyWarningThreshold();
		rebuildVisibleList();
		setStatusMessage("Sensors refreshed");
	}

	void App::setStatusMessage(const std::string& msg)
	{
		statusMessage_ = msg;
		statusMessageTime_ = std::chrono::steady_clock::now();
	}

	void App::onTrayOpen()
	{
		SDL_Event e{};
		e.type = SDL_EVENT_USER;
		e.user.code = 1;
		SDL_PushEvent(&e);
	}

	void App::onTrayToggleMonitoring()
	{
		SDL_Event e{}; e.type = SDL_EVENT_USER; e.user.code = 2; SDL_PushEvent(&e);
	}

	void App::onTrayToggleAutostart()
	{
		SDL_Event e{}; e.type = SDL_EVENT_USER; e.user.code = 3; SDL_PushEvent(&e);
	}

	void App::onTrayExit()
	{
		SDL_Event e{}; e.type = SDL_EVENT_USER; e.user.code = 4; SDL_PushEvent(&e);
	}

	std::string App::formatTemp(double v) const
	{
		if (v <= -1000.0)
		{
			return "N/A";
		}
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%.1f \xC2\xB0""C", v);
		return std::string(buf);
	}

	std::string App::formatInterval(int ms) const
	{
		char buf[32];
		if (ms % 1000 == 0)
		{
			std::snprintf(buf, sizeof(buf), "%d s", ms / 1000);
		}
		else
		{
			std::snprintf(buf, sizeof(buf), "%d ms", ms);
		}
		return buf;
	}

	ui::Color App::statusColor(SensorStatus st) const
	{
		switch (st)
		{
			case SensorStatus::Normal: return theme_.good;
			case SensorStatus::Warning: return theme_.warn;
			case SensorStatus::Critical: return theme_.crit;
			case SensorStatus::Unavailable: return theme_.muted;
		}
		return theme_.muted;
	}

	std::string App::statusText(SensorStatus st) const
	{
		return Sensor::statusName(st);
	}

	std::vector<std::shared_ptr<Sensor>> App::listedSensors() const
	{
		std::vector<std::shared_ptr<Sensor>> list = showAll_ ? sensors_.all() : sensors_.byCategory(selectedCategory_);
		list.erase(std::remove_if(list.begin(), list.end(), [this](const std::shared_ptr<Sensor>& s)
		{
			return !s || (!s->visible() && !showSettings_);
		}), list.end());
		std::sort(list.begin(), list.end(), [](auto& a, auto& b)
		{
			if (a->category() != b->category())
			{
				return static_cast<int>(a->category()) < static_cast<int>(b->category());
			}
			if (a->order() != b->order())
			{
				return a->order() < b->order();
			}
			return a->displayName() < b->displayName();
		});
		return list;
	}

	void App::rebuildVisibleList()
	{
		const auto list = listedSensors();
		if (selectedSensorId_.empty() && !list.empty())
		{
			selectedSensorId_ = list.front()->id();
		}
	}

	void App::saveConfig()
	{
		if (configPath_.empty())
		{
			return;
		}
		config_.sensors = sensors_.collectConfigs();
		config_.refreshIntervalMs = monitor_ ? monitor_->intervalMs() : config_.refreshIntervalMs;
		config_.historyMinutesDefault = historyWindowSec_ / 60;
		Config::save(configPath_, config_);
		Logger::instance().info("Configuration saved");
	}

	void App::applyConfigToRuntime()
	{
		if (monitor_) monitor_->setIntervalMs(config_.refreshIntervalMs);
		notifications_.setEnabled(config_.enableNotifications);
		alarms_.setCooldownSeconds(config_.alarmCooldownSeconds);
	}

	void App::applyWarningThreshold()
	{
		// storage drives run cooler and keep their own provider limits
		const double warn = config_.warningTempC;
		const double crit = std::max(95.0, warn + 5.0);
		for (const auto& s : sensors_.all())
		{
			if (!s || s->category() == SensorCategory::Storage)
			{
				continue;
			}
			const auto w = s->warningThreshold();
			const auto c = s->criticalThreshold();
			// a threshold disabled in the config stays disabled
			s->setThresholds(w ? std::optional<double>(warn) : std::nullopt, c ? std::optional<double>(crit) : std::nullopt);
		}
	}

	void App::setWarningTemp(double c)
	{
		c = std::clamp(std::round(c), kWarningTempMinC, kWarningTempMaxC);
		if (c == config_.warningTempC)
		{
			return;
		}
		config_.warningTempC = c;
		applyWarningThreshold();
		saveConfig();
	}

	void App::beginRenameSensor(const std::shared_ptr<Sensor>& sensor)
	{
		if (!sensor) return;
		selectedSensorId_ = sensor->id();
		renamingSensor_ = true;
		renameSensorId_ = sensor->id();
		renameBuffer_ = sensor->displayName();
		if (window_) SDL_StartTextInput(window_);
	}

	void App::cancelRenameSensor()
	{
		if (!renamingSensor_) return;
		renamingSensor_ = false;
		renameSensorId_.clear();
		renameBuffer_.clear();
		if (window_) SDL_StopTextInput(window_);
	}

	void App::commitRenameSensor()
	{
		if (!renamingSensor_) return;
		auto sensor = sensors_.findById(renameSensorId_);
		std::string trimmed = trimCopy(renameBuffer_);
		if (sensor)
		{
			if (trimmed.empty() || trimmed == sensor->name())
			{
				sensor->setDisplayName("");
			}
			else
			{
				sensor->setDisplayName(trimmed);
			}
			saveConfig();
			rebuildVisibleList();
			setStatusMessage("Sensor renamed: " + sensor->displayName());
		}
		cancelRenameSensor();
	}

	void App::addHit(const ui::Rect& rect, std::function<void(const SDL_MouseButtonEvent&)> onClick, bool pointer)
	{
		ui::Rect r = rect;
		if (hitClipActive_)
		{
			const float x0 = std::max(r.x, hitClip_.x);
			const float y0 = std::max(r.y, hitClip_.y);
			const float x1 = std::min(r.x + r.w, hitClip_.x + hitClip_.w);
			const float y1 = std::min(r.y + r.h, hitClip_.y + hitClip_.h);
			if (x1 <= x0 || y1 <= y0)
			{
				return;
			}
			r = ui::Rect{x0, y0, x1 - x0, y1 - y0};
		}
		hits_.push_back(HitRegion{r, std::move(onClick), pointer});
	}

	bool App::hovered(const ui::Rect& rect) const
	{
		if (hoverBlocked_ || !ui::pointInRect(mouseX_, mouseY_, rect))
		{
			return false;
		}
		return !hitClipActive_ || ui::pointInRect(mouseX_, mouseY_, hitClip_);
	}

	void App::updateCursor()
	{
		bool pointer = false;
		for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
		{
			if (ui::pointInRect(mouseX_, mouseY_, it->rect))
			{
				pointer = it->pointer;
				break;
			}
		}
		if (pointer != pointerCursor_)
		{
			pointerCursor_ = pointer;
			SDL_Cursor* c = pointer ? cursorPointer_ : cursorDefault_;
			if (c)
			{
				SDL_SetCursor(c);
			}
		}
	}

	void App::handleEvent(const SDL_Event& e)
	{
		if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
		{
			requestClose();
		}
		else if (e.type == SDL_EVENT_WINDOW_RESIZED)
		{
			windowW_ = e.window.data1;
			windowH_ = e.window.data2;
		}
		else if (e.type == SDL_EVENT_WINDOW_MAXIMIZED)
		{
			maximized_ = true;
		}
		else if (e.type == SDL_EVENT_WINDOW_RESTORED)
		{
			maximized_ = false;
		}
		else if (e.type == SDL_EVENT_WINDOW_MOUSE_LEAVE)
		{
			mouseX_ = -1.0f;
			mouseY_ = -1.0f;
		}
		else if (e.type == SDL_EVENT_MOUSE_MOTION)
		{
			mouseX_ = e.motion.x;
			mouseY_ = e.motion.y;
		}
		else if (e.type == SDL_EVENT_MOUSE_WHEEL)
		{
			if (showSettings_)
			{
				if (ui::pointInRect(mouseX_, mouseY_, settingsListViewport_))
				{
					settingsScrollY_ = std::clamp(settingsScrollY_ - e.wheel.y * 34.0f, 0.0f, settingsMaxScroll_);
				}
			}
			else if (ui::pointInRect(mouseX_, mouseY_, listViewport_))
			{
				scrollY_ = std::clamp(scrollY_ - e.wheel.y * 40.0f, 0.0f, maxScroll_);
			}
		}
		else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
		{
			if (e.button.button == SDL_BUTTON_LEFT)
			{
				mouseDown_ = true;
				mouseX_ = e.button.x;
				mouseY_ = e.button.y;
				for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
				{
					if (ui::pointInRect(e.button.x, e.button.y, it->rect))
					{
						auto action = it->onClick; // regions are rebuilt on the next frame
						if (action)
						{
							action(e.button);
						}
						return;
					}
				}
				cancelRenameSensor();
			}
		}
		else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP)
		{
			if (e.button.button == SDL_BUTTON_LEFT)
			{
				mouseDown_ = false;
			}
		}
		else if (e.type == SDL_EVENT_TEXT_INPUT)
		{
			if (renamingSensor_ && e.text.text)
			{
				for (const unsigned char* p = reinterpret_cast<const unsigned char*>(e.text.text); *p; ++p)
				{
					if (*p >= 0x20 && *p != 0x7F && renameBuffer_.size() < 64)
					{
						renameBuffer_.push_back(static_cast<char>(*p));
					}
				}
			}
		}
		else if (e.type == SDL_EVENT_KEY_DOWN)
		{
			if (renamingSensor_)
			{
				if (e.key.key == SDLK_ESCAPE)
				{
					cancelRenameSensor();
				}
				else if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER)
				{
					commitRenameSensor();
				}
				else if (e.key.key == SDLK_BACKSPACE)
				{
					popUtf8Char(renameBuffer_);
				}
				else if (e.key.key == SDLK_U && (e.key.mod & SDL_KMOD_CTRL) != 0)
				{
					renameBuffer_.clear();
				}
				return;
			}
			if (e.key.key == SDLK_ESCAPE)
			{
				if (showSettings_)
				{
					showSettings_ = false;
					rebuildVisibleList();
				}
				else
				{
					toggleWindowVisible(false);
				}
			}
			else if (e.key.key == SDLK_F2)
			{
				if (!showSettings_)
				{
					beginRenameSensor(sensors_.findById(selectedSensorId_));
				}
			}
			else if (e.key.key == SDLK_F11)
			{
				toggleMaximized();
			}
			else if (e.key.key == SDLK_R)
			{
				sensors_.resetMinMaxAll();
				setStatusMessage("Min/Max reset");
			}
			else if (e.key.key == SDLK_F5)
			{
				refreshSensors();
			}
		}
		else if (e.type == SDL_EVENT_USER)
		{
			if (e.user.code == 1)
			{
				toggleWindowVisible(true);
			}
			else if (e.user.code == 2)
			{
				setMonitoringEnabled(!monitoringEnabled_);
			}
			else if (e.user.code == 3)
			{
				config_.startWithSystem = !config_.startWithSystem;
				if (config_.startWithSystem)
				{
					Autostart::enable(execPath_);
				}
				else
				{
					Autostart::disable();
				}
				saveConfig();
			}
			else if (e.user.code == 4)
			{
				running_ = false;
			}
			else if (e.user.code == 5)
			{
				toggleWindowVisible(false);
			}
		}
	}

	void App::renderTitleBar()
	{
		ui::Renderer& r = *renderer_;
		const float W = static_cast<float>(windowW_);
		r.fillRect(SDL_FRect{0, 0, W, kTitleH}, theme_.chrome);
		r.fillRect(SDL_FRect{0, kTitleH - 1.0f, W, 1.0f}, theme_.borderSoft);
		const SDL_FRect logo{14.0f, (kTitleH - 24.0f) / 2.0f, 24.0f, 24.0f};
		r.fillRoundRectGradient(logo, 7.0f, ui::mix(theme_.accent, ui::Color{255, 255, 255, 255}, 0.18f), ui::mix(theme_.accent, ui::Color{40, 60, 160, 255}, 0.35f));
		const float lx = logo.x;
		const float ly = logo.y;
		r.drawPolyline({
			SDL_FPoint{lx + 4.0f, ly + 13.0f}, SDL_FPoint{lx + 8.0f, ly + 13.0f}, SDL_FPoint{lx + 10.5f, ly + 7.0f},
			SDL_FPoint{lx + 13.5f, ly + 18.0f}, SDL_FPoint{lx + 16.0f, ly + 11.0f}, SDL_FPoint{lx + 17.5f, ly + 13.0f},
			SDL_FPoint{lx + 20.0f, ly + 13.0f}}, {}, ui::Color{255, 255, 255, 255}, 1.7f
		);

		// title + description on one baseline
		const float baseline = std::round(kTitleH / 2.0f + 5.0f);
		const float titleX = logo.x + logo.w + 11.0f;
		r.drawText("SensorWatch", titleX, baseline - r.textAscent(15.0f), theme_.text, 15.0f);
		const float sepX = titleX + r.textWidth("SensorWatch", 15.0f) + 10.0f;
		r.fillRect(SDL_FRect{sepX, baseline - 11.0f, 1.0f, 12.0f}, theme_.border);
		r.drawText("Linux Hardware Monitor", sepX + 11.0f, baseline - r.textAscent(12.0f), theme_.textDim, 12.0f);

		// window controls
		const ui::Rect bClose{W - kWinBtnW, 0.0f, kWinBtnW, kTitleH - 1.0f};
		const ui::Rect bMax{W - kWinBtnW * 2.0f, 0.0f, kWinBtnW, kTitleH - 1.0f};
		const ui::Rect bMin{W - kWinBtnW * 3.0f, 0.0f, kWinBtnW, kTitleH - 1.0f};

		// live status pill
		const bool live = monitoringEnabled_;
		const std::string pillText = live ? ("Live  " + formatInterval(monitor_ ? monitor_->intervalMs() : config_.refreshIntervalMs)) : "Paused";
		const ui::Color pillFg = live ? theme_.good : theme_.warn;
		const float pw = ui::pillWidth(r, pillText, 22.0f, 11.0f, true);
		const float px = bMin.x - 14.0f - pw;
		if (px > sepX + 200.0f)
		{
			ui::drawPill(r, px, (kTitleH - 22.0f) / 2.0f, 22.0f, pillText, pillFg, ui::withAlpha(pillFg, 26), 11.0f, true);
		}

		const bool minHover = ui::pointInRect(mouseX_, mouseY_, bMin);
		const bool maxHover = ui::pointInRect(mouseX_, mouseY_, bMax);
		const bool closeHover = ui::pointInRect(mouseX_, mouseY_, bClose);
		const ui::Color hoverBg{34, 38, 48, 255};
		if (minHover) r.fillRect(ui::toFRect(bMin), hoverBg);
		if (maxHover) r.fillRect(ui::toFRect(bMax), hoverBg);
		if (closeHover) r.fillRect(ui::toFRect(bClose), ui::Color{226, 62, 62, 255});

		const float cy = std::round(kTitleH / 2.0f);
		// minimize
		{
			const float cx = std::round(bMin.x + bMin.w / 2.0f);
			r.drawLineAA(cx - 5.5f, cy + 0.5f, cx + 5.5f, cy + 0.5f, minHover ? theme_.text : theme_.textDim, 1.3f);
		}
		// maximize / restore
		{
			const float cx = std::round(bMax.x + bMax.w / 2.0f);
			const ui::Color ic = maxHover ? theme_.text : theme_.textDim;
			if (maximized_)
			{
				r.strokeRoundRect(SDL_FRect{cx - 2.5f, cy - 6.5f, 9.0f, 9.0f}, 2.0f, ic, 1.3f);
				r.fillRoundRect(SDL_FRect{cx - 6.5f, cy - 2.5f, 9.0f, 9.0f}, 2.0f, maxHover ? hoverBg : theme_.chrome);
				r.strokeRoundRect(SDL_FRect{cx - 6.5f, cy - 2.5f, 9.0f, 9.0f}, 2.0f, ic, 1.3f);
			}
			else
			{
				r.strokeRoundRect(SDL_FRect{cx - 5.5f, cy - 5.5f, 11.0f, 11.0f}, 2.5f, ic, 1.3f);
			}
		}
		// close
		{
			const float cx = std::round(bClose.x + bClose.w / 2.0f);
			const ui::Color ic = closeHover ? ui::Color{255, 255, 255, 255} : theme_.textDim;
			r.drawLineAA(cx - 5.0f, cy - 5.0f, cx + 5.0f, cy + 5.0f, ic, 1.4f);
			r.drawLineAA(cx + 5.0f, cy - 5.0f, cx - 5.0f, cy + 5.0f, ic, 1.4f);
		}

		addHit(bMin, [this](const SDL_MouseButtonEvent&) { SDL_MinimizeWindow(window_); }, false);
		addHit(bMax, [this](const SDL_MouseButtonEvent&) { toggleMaximized(); }, false);
		addHit(bClose, [this](const SDL_MouseButtonEvent&) { requestClose(); }, false);
	}

	void App::renderWindowFrame()
	{
		if (maximized_)
		{
			return;
		}
		ui::Renderer& r = *renderer_;
		r.drawRect(SDL_FRect{0, 0, static_cast<float>(windowW_), static_cast<float>(windowH_)}, theme_.border);
	}

	void App::renderSidebar()
	{
		ui::Renderer& r = *renderer_;
		const float H = static_cast<float>(windowH_);
		const float sbW = sidebarWidth(windowW_);
		r.fillRect(SDL_FRect{0, kTitleH, sbW, H - kTitleH}, theme_.chrome);
		r.fillRect(SDL_FRect{sbW - 1.0f, kTitleH, 1.0f, H - kTitleH}, theme_.borderSoft);
		r.drawText("SENSORS", 26.0f, kTitleH + 20.0f, theme_.textFaint, 11.0f);
		const float x = 12.0f;
		const float w = sbW - 24.0f;
		const float h = 38.0f;
		float y = kTitleH + 42.0f;
		for (const auto& c : kCategories)
		{
			const ui::Rect item{x, y, w, h};
			const bool active = c.all ? showAll_ : (!showAll_ && selectedCategory_ == c.cat);
			const bool hover = hovered(item);
			if (active)
			{
				r.fillRoundRect(ui::toFRect(item), theme_.radiusSmall, ui::withAlpha(theme_.accent, 30));
				r.fillRoundRect(SDL_FRect{x, y + 10.0f, 3.0f, h - 20.0f}, 1.5f, theme_.accent);
			}
			else if (hover)
			{
				r.fillRoundRect(ui::toFRect(item), theme_.radiusSmall, theme_.panelAlt);
			}
			r.drawText(c.name, x + 16.0f, y + (h - r.textHeight(13.0f)) / 2.0f, active || hover ? theme_.text : theme_.textDim, 13.0f);

			std::size_t count = 0;
			for (const auto& s : (c.all ? sensors_.all() : sensors_.byCategory(c.cat)))
			{
				if (s && s->visible())
				{
					++count;
				}
			}
			const std::string cnt = std::to_string(count);
			const float pw = ui::pillWidth(r, cnt, 18.0f, 11.0f);
			ui::drawPill(r, x + w - 10.0f - pw, y + (h - 18.0f) / 2.0f, 18.0f, cnt, active ? theme_.text : theme_.textFaint, active ? ui::withAlpha(theme_.accent, 60) : theme_.panel, 11.0f);

			addHit(item, [this, c](const SDL_MouseButtonEvent&)
			{
				cancelRenameSensor();
				showAll_ = c.all;
				selectedCategory_ = c.cat;
				scrollY_ = 0.0f;
				rebuildVisibleList();
			});
			y += h + 4.0f;
		}

		// monitoring card
		const ui::Rect card{12.0f, H - 102.0f, w, 88.0f};
		ui::drawPanel(r, card, theme_, false);
		const ui::Rect row{card.x, card.y, card.w, 44.0f};
		r.drawText("Monitoring", card.x + 14.0f, card.y + 14.0f, theme_.text, 13.0f);
		ui::drawToggle(r, ui::Rect{card.x + card.w - 14.0f - 36.0f, card.y + 13.0f, 36.0f, 20.0f}, monitoringEnabled_, hovered(row), theme_);
		addHit(row, [this](const SDL_MouseButtonEvent&) { setMonitoringEnabled(!monitoringEnabled_); });
		const std::string sub = monitoringEnabled_ ? ("Polling every " + formatInterval(config_.refreshIntervalMs)) : "Paused";
		r.drawText(sub, card.x + 14.0f, card.y + 42.0f, monitoringEnabled_ ? theme_.textDim : theme_.warn, 11.0f);
		r.drawText(std::string("Version ") + SENSORWATCH_VERSION, card.x + 14.0f, card.y + 62.0f, theme_.textFaint, 11.0f);
	}

	void App::renderHeader()
	{
		ui::Renderer& r = *renderer_;
		const float W = static_cast<float>(windowW_);
		const float x = sidebarWidth(windowW_) + kPad;
		const float baseline = std::round(kTitleH + kHeaderH / 2.0f + 8.0f);

		// actions (laid out first so the heading can avoid them)
		const bool compact = windowW_ < kCompactBelowW;
		const float bh = 32.0f;
		const float by = kTitleH + (kHeaderH - bh) / 2.0f;
		float bx = W - kPad;
		const ui::Rect bSettings{bx - (compact ? 88.0f : 100.0f), by, compact ? 88.0f : 100.0f, bh};
		bx = bSettings.x - 8.0f;
		const ui::Rect bReset{bx - (compact ? 72.0f : 124.0f), by, compact ? 72.0f : 124.0f, bh};
		bx = bReset.x - 8.0f;
		const ui::Rect bRefresh{bx - (compact ? 82.0f : 90.0f), by, compact ? 82.0f : 90.0f, bh};
		const float headerMaxX = bRefresh.x - 16.0f;

		const std::string fullTitle = showAll_ ? "Overview" : std::string(Sensor::categoryName(selectedCategory_)) + " Sensors";
		const std::string title = fitText(r, fullTitle, headerMaxX - x, 22.0f);
		r.drawText(title, x, baseline - r.textAscent(22.0f), theme_.text, 22.0f);

		// inline summary next to the heading
		const auto list = listedSensors();
		int warn = 0, crit = 0;
		for (const auto& s : list)
		{
			const auto st = s->status();
			if (st == SensorStatus::Warning) ++warn;
			if (st == SensorStatus::Critical) ++crit;
		}
		std::vector<std::pair<std::string, ui::Color>> meta;
		meta.emplace_back(std::to_string(list.size()) + (list.size() == 1 ? " sensor" : " sensors"), theme_.textDim);
		if (crit > 0) meta.emplace_back(std::to_string(crit) + " critical", theme_.crit);
		if (warn > 0) meta.emplace_back(std::to_string(warn) + (warn == 1 ? " warning" : " warnings"), theme_.warn);
		if (crit == 0 && warn == 0 && !list.empty()) meta.emplace_back("all normal", theme_.good);
		// drop trailing meta parts that would run into the buttons
		const float metaX = x + r.textWidth(title, 22.0f) + 14.0f;
		while (!meta.empty() && metaX + metaLineWidth(r, meta, 12.0f) > headerMaxX)
		{
			meta.pop_back();
		}
		drawMetaLine(r, metaX, baseline, meta, theme_.textFaint, 12.0f);

		ui::drawButtonEx(r, bRefresh, "Refresh", theme_, ui::ButtonKind::Secondary, hovered(bRefresh));
		ui::drawButtonEx(r, bReset, compact ? "Reset" : "Reset Min/Max", theme_, ui::ButtonKind::Secondary, hovered(bReset));
		ui::drawButtonEx(r, bSettings, "Settings", theme_, showSettings_ ? ui::ButtonKind::Primary : ui::ButtonKind::Secondary, hovered(bSettings));
		addHit(bRefresh, [this](const SDL_MouseButtonEvent&) { refreshSensors(); });
		addHit(bReset, [this](const SDL_MouseButtonEvent&)
		{
			sensors_.resetMinMaxAll();
			setStatusMessage("Min/Max reset");
		});
		addHit(bSettings, [this](const SDL_MouseButtonEvent&)
		{
			cancelRenameSensor();
			showSettings_ = !showSettings_;
			settingsScrollY_ = 0.0f;
			rebuildVisibleList();
		});
	}

	void App::renderSensorList()
	{
		ui::Renderer& r = *renderer_;
		const Layout L = computeLayout(windowW_, windowH_);
		const ui::Rect& area = L.list;
		const auto list = listedSensors();

		const std::string section = showAll_ ? "ALL SENSORS" : (std::string(Sensor::categoryName(selectedCategory_)) + " SENSORS");
		std::string upper = section;
		std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
		r.drawText(upper, area.x + 2.0f, area.y, theme_.textFaint, 11.0f);
		if (showSettings_)
		{
			r.drawText("hidden sensors shown", area.x + r.textWidth(upper, 11.0f) + 12.0f, area.y, theme_.textFaint, 11.0f);
		}

		const ui::Rect viewport{area.x, area.y + 24.0f, area.w, area.h - 24.0f};
		listViewport_ = viewport;
		const float cardH = 72.0f;
		const float gap = 10.0f;
		const std::size_t n = list.size();
		const float contentH = n > 0 ? static_cast<float>(n) * cardH + static_cast<float>(n - 1) * gap : 0.0f;
		maxScroll_ = std::max(0.0f, contentH - viewport.h);
		scrollY_ = std::clamp(scrollY_, 0.0f, maxScroll_);
		const bool scrollable = maxScroll_ > 0.0f;
		const float cardW = viewport.w - (scrollable ? 14.0f : 0.0f);

		if (list.empty())
		{
			const std::string msg = "No sensors in this category";
			r.drawText(msg, viewport.x + (viewport.w - r.textWidth(msg, 13.0f)) / 2.0f, viewport.y + 60.0f, theme_.textDim, 13.0f);
			return;
		}

		const SDL_Rect clip{static_cast<int>(viewport.x) - 2, static_cast<int>(viewport.y), static_cast<int>(viewport.w) + 4, static_cast<int>(viewport.h)};
		SDL_SetRenderClipRect(r.raw(), &clip);
		hitClipActive_ = true;
		hitClip_ = viewport;

		float y = viewport.y - scrollY_;
		for (const auto& s : list)
		{
			const ui::Rect card{viewport.x, y, cardW, cardH};
			y += cardH + gap;
			if (card.y + card.h < viewport.y || card.y > viewport.y + viewport.h)
			{
				continue;
			}
			const bool selected = s->id() == selectedSensorId_;
			const bool hover = hovered(card);
			const SDL_FRect fr = ui::toFRect(card);
			r.fillRoundRect(fr, theme_.radius, selected ? theme_.panelAlt : (hover ? ui::mix(theme_.panel, theme_.panelAlt, 0.5f) : theme_.panel));
			r.strokeRoundRect(fr, theme_.radius, selected ? ui::withAlpha(theme_.accent, 150) : theme_.borderSoft, selected ? 1.3f : 1.0f);

			const auto st = s->status();
			const ui::Color sc = statusColor(st);
			const bool dimmed = !s->visible();

			// category tile
			const SDL_FRect tile{card.x + 14.0f, card.y + (cardH - 40.0f) / 2.0f, 40.0f, 40.0f};
			r.fillRoundRect(tile, 9.0f, ui::withAlpha(sc, 30));
			const std::string tag = categoryShort(s->category());
			r.drawText(tag, tile.x + (tile.w - r.textWidth(tag, 11.0f)) / 2.0f, tile.y + (tile.h - r.textHeight(11.0f)) / 2.0f, sc, 11.0f);

			// visibility checkbox
			const ui::Rect visBox{card.x + card.w - 14.0f - 18.0f, card.y + (cardH - 18.0f) / 2.0f, 18.0f, 18.0f};
			ui::drawCheckbox(r, visBox, s->visible(), hovered(visBox), theme_);

			// value + status on the right
			const float rightEdge = visBox.x - 16.0f;
			const std::string cur = s->available() ? formatTemp(s->current()) : "--";
			const float curW = r.textWidth(cur, 22.0f);
			r.drawText(cur, rightEdge - curW, card.y + 12.0f, dimmed ? theme_.textDim : theme_.text, 22.0f);
			const std::string stText = statusText(st);
			const float pw = ui::pillWidth(r, stText, 18.0f, 11.0f, true);
			ui::drawPill(r, rightEdge - pw, card.y + 42.0f, 18.0f, stText, sc, ui::withAlpha(sc, 26), 11.0f, true);

			// texts on the left
			const float tx = tile.x + tile.w + 14.0f;
			const float maxLeftW = std::min(rightEdge - curW, rightEdge - pw) - tx - 14.0f;
			const bool editingThis = renamingSensor_ && s->id() == renameSensorId_;
			const std::string cardTitle = editingThis ? renameBuffer_ : s->displayName();
			r.drawText(fitText(r, cardTitle, maxLeftW, 15.0f), tx, card.y + 12.0f, editingThis ? theme_.accent : (dimmed ? theme_.textDim : theme_.text), 15.0f);
			r.drawText(fitText(r, s->source(), maxLeftW, 11.0f), tx, card.y + 33.0f, theme_.textDim, 11.0f);
			const std::string minmax = "min " + (s->hasValue() ? formatTemp(s->minValue()) : std::string("--")) + "   max " + (s->hasValue() ? formatTemp(s->maxValue()) : std::string("--"));
			r.drawText(fitText(r, minmax, maxLeftW, 11.0f), tx, card.y + 50.0f, theme_.textFaint, 11.0f);

			const std::shared_ptr<Sensor> sensor = s;
			addHit(card, [this, sensor](const SDL_MouseButtonEvent& b)
			{
				selectedSensorId_ = sensor->id();
				if (b.clicks >= 2)
				{
					beginRenameSensor(sensor);
				}
				else if (renamingSensor_ && renameSensorId_ != sensor->id())
				{
					cancelRenameSensor();
				}
			});
			addHit(visBox, [this, sensor](const SDL_MouseButtonEvent&)
			{
				cancelRenameSensor();
				selectedSensorId_ = sensor->id();
				sensor->setVisible(!sensor->visible());
				saveConfig();
				rebuildVisibleList();
			});
		}

		hitClipActive_ = false;
		SDL_SetRenderClipRect(r.raw(), nullptr);

		if (scrollable)
		{
			const float trackX = viewport.x + viewport.w - 5.0f;
			const float trackH = viewport.h;
			const float thumbH = std::max(36.0f, trackH * (viewport.h / contentH));
			const float thumbY = viewport.y + (scrollY_ / maxScroll_) * (trackH - thumbH);
			r.fillRoundRect(SDL_FRect{trackX, viewport.y, 5.0f, trackH}, 2.5f, ui::withAlpha(theme_.border, 90));
			r.fillRoundRect(SDL_FRect{trackX, thumbY, 5.0f, thumbH}, 2.5f, ui::pointInRect(mouseX_, mouseY_, viewport) ? theme_.textFaint : theme_.border);
		}
	}

	void App::renderDetailsColumn()
	{
		ui::Renderer& r = *renderer_;
		const Layout L = computeLayout(windowW_, windowH_);
		const std::shared_ptr<Sensor> sensor = sensors_.findById(selectedSensorId_);

		// chart card
		const ui::Rect& c = L.chart;
		ui::drawPanel(r, c, theme_, false);
		const float segW = std::clamp(c.w * 0.6f - 20.0f, 230.0f, 310.0f);
		const ui::Rect seg{c.x + c.w - 16.0f - segW, c.y + 14.0f, segW, 30.0f};
		std::vector<std::string> labels;
		int active = -1, hoverIdx = -1;
		const int nRanges = static_cast<int>(std::size(kHistoryRanges));
		for (int i = 0; i < nRanges; ++i)
		{
			labels.emplace_back(kHistoryRanges[i].label);
			if (kHistoryRanges[i].seconds == historyWindowSec_) active = i;
			const ui::Rect sr = ui::segmentRect(seg, nRanges, i);
			if (hovered(sr)) hoverIdx = i;
			const int secs = kHistoryRanges[i].seconds;
			addHit(sr, [this, secs](const SDL_MouseButtonEvent&) { setHistoryWindow(secs); });
		}
		ui::drawSegmented(r, seg, labels, active, hoverIdx, theme_);

		if (sensor)
		{
			const auto samples = monitor_ ? monitor_->historyFor(sensor->id()) : std::vector<HistorySample>{};
			const auto st = sensor->status();
			const ui::Color sc = statusColor(st);
			r.drawText(fitText(r, sensor->displayName(), seg.x - c.x - 34.0f, 13.0f), c.x + 18.0f, c.y + 14.0f, theme_.textDim, 13.0f);
			const std::string cur = sensor->available() ? formatTemp(sensor->current()) : "Unavailable";
			r.drawText(cur, c.x + 18.0f, c.y + 34.0f, theme_.text, 22.0f);
			const float pillX = c.x + 18.0f + r.textWidth(cur, 22.0f) + 10.0f;
			ui::drawPill(r, pillX, c.y + 38.0f, 20.0f, statusText(st), sc, ui::withAlpha(sc, 26), 11.0f, true);

			// range statistics under the segmented control
			if (!samples.empty())
			{
				double mn = samples.front().valueC, mx = mn, sum = 0.0;
				for (const auto& s : samples)
				{
					mn = std::min(mn, s.valueC);
					mx = std::max(mx, s.valueC);
					sum += s.valueC;
				}
				// fall back to a shorter form (or nothing) when it would hit the status pill
				const float minX = pillX + ui::pillWidth(r, statusText(st), 20.0f, 11.0f, true) + 12.0f;
				const double avg = sum / static_cast<double>(samples.size());
				char buf[96];
				std::snprintf(buf, sizeof(buf), "min %.1f\xC2\xB0   avg %.1f\xC2\xB0   max %.1f\xC2\xB0", mn, avg, mx);
				if (seg.x + seg.w - r.textWidth(buf, 11.0f) < minX)
				{
					std::snprintf(buf, sizeof(buf), "%.0f / %.0f / %.0f\xC2\xB0", mn, avg, mx);
				}
				const float statsX = seg.x + seg.w - r.textWidth(buf, 11.0f);
				if (statsX >= minX)
				{
					r.drawText(buf, statsX, c.y + 52.0f, theme_.textFaint, 11.0f);
				}
			}

			ui::ChartOptions opt;
			opt.warn = sensor->warningThreshold().value_or(0.0);
			opt.crit = sensor->criticalThreshold().value_or(0.0);
			opt.windowSec = static_cast<double>(historyWindowSec_);
			if (!hoverBlocked_)
			{
				opt.mouseX = mouseX_;
				opt.mouseY = mouseY_;
			}
			ui::drawTemperatureChart(r, ui::Rect{c.x + 10.0f, c.y + 76.0f, c.w - 24.0f, c.h - 86.0f}, samples, theme_, opt);
		}
		else
		{
			const std::string msg = "Select a sensor to see its history";
			r.drawText(msg, c.x + (c.w - r.textWidth(msg, 13.0f)) / 2.0f, c.y + c.h / 2.0f, theme_.textDim, 13.0f);
		}

		// details card
		const ui::Rect& info = L.info;
		if (info.h < 60.0f)
		{
			return;
		}
		ui::drawPanel(r, info, theme_, false);
		r.drawText("Details", info.x + 18.0f, info.y + 16.0f, theme_.text, 13.0f);
		if (!sensor)
		{
			r.drawText("Select a sensor to view details.", info.x + 18.0f, info.y + 46.0f, theme_.textDim, 12.0f);
			return;
		}

		const SDL_Rect clip{static_cast<int>(info.x), static_cast<int>(info.y), static_cast<int>(info.w), static_cast<int>(info.h) - 6};
		SDL_SetRenderClipRect(r.raw(), &clip);
		hitClipActive_ = true;
		hitClip_ = info;

		float yy = info.y + 50.0f;
		const bool renamingThis = renamingSensor_ && renameSensorId_ == sensor->id();
		if (renamingThis)
		{
			const ui::Rect input{info.x + 18.0f, info.y + 48.0f, info.w - 36.0f, 32.0f};
			r.fillRoundRect(ui::toFRect(input), theme_.radiusSmall, theme_.inset);
			r.strokeRoundRect(ui::toFRect(input), theme_.radiusSmall, theme_.accent, 1.3f);
			const bool showCursor = ((SDL_GetTicks() / 500) % 2) == 0;
			std::string shown = renameBuffer_;
			const float maxInputW = input.w - 20.0f;
			while (!shown.empty() && r.textWidth(shown + "|", 13.0f) > maxInputW)
			{
				std::size_t advance = 1;
				while (advance < shown.size() && (static_cast<unsigned char>(shown[advance]) & 0xC0) == 0x80)
				{
					++advance;
				}
				shown.erase(0, advance);
			}
			const float ty = input.y + (input.h - r.textHeight(13.0f)) / 2.0f;
			r.drawText(shown, input.x + 10.0f, ty, theme_.text, 13.0f);
			if (showCursor)
			{
				const float cx = input.x + 10.0f + r.textWidth(shown, 13.0f) + 1.0f;
				r.fillRect(SDL_FRect{cx, input.y + 8.0f, 1.5f, input.h - 16.0f}, theme_.accent);
			}
			addHit(input, [](const SDL_MouseButtonEvent&) {}, false);

			const float by = input.y + input.h + 10.0f;
			const ui::Rect bSave{info.x + 18.0f, by, 80.0f, 30.0f};
			const ui::Rect bCancel{bSave.x + bSave.w + 8.0f, by, 80.0f, 30.0f};
			const ui::Rect bDefault{bCancel.x + bCancel.w + 8.0f, by, 84.0f, 30.0f};
			ui::drawButtonEx(r, bSave, "Save", theme_, ui::ButtonKind::Primary, hovered(bSave));
			ui::drawButtonEx(r, bCancel, "Cancel", theme_, ui::ButtonKind::Secondary, hovered(bCancel));
			ui::drawButtonEx(r, bDefault, "Default", theme_, ui::ButtonKind::Ghost, hovered(bDefault));
			addHit(bSave, [this](const SDL_MouseButtonEvent&) { commitRenameSensor(); });
			addHit(bCancel, [this](const SDL_MouseButtonEvent&) { cancelRenameSensor(); });
			addHit(bDefault, [this, sensor](const SDL_MouseButtonEvent&)
			{
				sensor->setDisplayName("");
				saveConfig();
				rebuildVisibleList();
				setStatusMessage("Sensor name reset to default");
				cancelRenameSensor();
			});
			yy = by + 42.0f;
		}
		else
		{
			const ui::Rect bRename{info.x + info.w - 18.0f - 78.0f, info.y + 10.0f, 78.0f, 28.0f};
			ui::drawButtonEx(r, bRename, "Rename", theme_, ui::ButtonKind::Secondary, hovered(bRename), 12.0f);
			addHit(bRename, [this, sensor](const SDL_MouseButtonEvent&) { beginRenameSensor(sensor); });
		}

		std::vector<std::tuple<std::string, std::string, ui::Color>> rows;
		if (!renamingThis)
		{
			rows.emplace_back("Name", sensor->displayName(), theme_.text);
		}
		rows.emplace_back("Sensor ID", sensor->id(), theme_.textDim);
		rows.emplace_back("Source", sensor->source(), theme_.textDim);
		rows.emplace_back("Category", Sensor::categoryName(sensor->category()), theme_.text);
		rows.emplace_back("Status", statusText(sensor->status()), statusColor(sensor->status()));
		rows.emplace_back("Current", sensor->available() ? formatTemp(sensor->current()) : "Unavailable", theme_.text);
		rows.emplace_back("Minimum", sensor->hasValue() ? formatTemp(sensor->minValue()) : "--", theme_.text);
		rows.emplace_back("Maximum", sensor->hasValue() ? formatTemp(sensor->maxValue()) : "--", theme_.text);
		if (sensor->warningThreshold())
		{
			rows.emplace_back("Warning at", formatTemp(*sensor->warningThreshold()), theme_.warn);
		}
		if (sensor->criticalThreshold())
		{
			rows.emplace_back("Critical at", formatTemp(*sensor->criticalThreshold()), theme_.crit);
		}
		const float rowH = 26.0f;
		for (std::size_t i = 0; i < rows.size(); ++i)
		{
			const auto& [label, value, color] = rows[i];
			if (i > 0)
			{
				r.fillRect(SDL_FRect{info.x + 18.0f, yy, info.w - 36.0f, 1.0f}, theme_.borderSoft);
			}
			const float ty = yy + (rowH - r.textHeight(12.0f)) / 2.0f;
			r.drawText(label, info.x + 18.0f, ty, theme_.textDim, 12.0f);
			const float labelW = 96.0f;
			const std::string v = fitText(r, value, info.w - 36.0f - labelW, 12.0f);
			r.drawText(v, info.x + info.w - 18.0f - r.textWidth(v, 12.0f), ty, color, 12.0f);
			yy += rowH;
		}

		hitClipActive_ = false;
		SDL_SetRenderClipRect(r.raw(), nullptr);
	}

	void App::renderSettingsPanel()
	{
		if (!showSettings_)
		{
			return;
		}
		ui::Renderer& r = *renderer_;
		const float W = static_cast<float>(windowW_);
		const float H = static_cast<float>(windowH_);
		const ui::Rect overlay{0.0f, kTitleH, W, H - kTitleH};
		r.fillRect(ui::toFRect(overlay), ui::Color{4, 6, 10, 165});
		addHit(overlay, [this](const SDL_MouseButtonEvent&)
		{
			showSettings_ = false;
			rebuildVisibleList();
		}, false);

		const float pw = std::min(760.0f, W - (W < 900.0f ? 40.0f : 80.0f));
		const float ph = H - kTitleH - 60.0f;
		const ui::Rect p{std::round((W - pw) / 2.0f), kTitleH + 30.0f, pw, ph};
		r.fillRoundRect(SDL_FRect{p.x - 6.0f, p.y + 2.0f, p.w + 12.0f, p.h + 14.0f}, 18.0f, ui::Color{0, 0, 0, 70});
		r.fillRoundRect(ui::toFRect(p), 14.0f, theme_.panel);
		r.strokeRoundRect(ui::toFRect(p), 14.0f, theme_.border, 1.0f);
		addHit(p, [](const SDL_MouseButtonEvent&) {}, false);

		const float x = p.x + 26.0f;
		const float right = p.x + p.w - 26.0f;
		r.drawText("Settings", x, p.y + 22.0f, theme_.text, 20.0f);
		const ui::Rect bClose{right - 76.0f, p.y + 18.0f, 76.0f, 30.0f};
		ui::drawButtonEx(r, bClose, "Close", theme_, ui::ButtonKind::Secondary, ui::pointInRect(mouseX_, mouseY_, bClose));
		addHit(bClose, [this](const SDL_MouseButtonEvent&)
		{
			showSettings_ = false;
			rebuildVisibleList();
		});
		r.fillRect(SDL_FRect{p.x, p.y + 64.0f, p.w, 1.0f}, theme_.borderSoft);

		auto rowLabel = [&](float y, const std::string& title, const std::string& desc)
		{
			r.drawText(title, x, y + 2.0f, theme_.text, 13.0f);
			r.drawText(desc, x, y + 21.0f, theme_.textDim, 11.0f);
		};

		// refresh interval
		float y = p.y + 82.0f;
		rowLabel(y, "Refresh interval", "How often the sensors are polled");
		{
			const ui::Rect seg{right - 320.0f, y + 2.0f, 320.0f, 32.0f};
			std::vector<std::string> labels;
			int active = -1, hoverIdx = -1;
			const int n = static_cast<int>(std::size(kIntervals));
			for (int i = 0; i < n; ++i)
			{
				const int iv = kIntervals[i];
				labels.push_back(formatInterval(iv));
				if (config_.refreshIntervalMs == iv) active = i;
				const ui::Rect sr = ui::segmentRect(seg, n, i);
				if (ui::pointInRect(mouseX_, mouseY_, sr)) hoverIdx = i;
				addHit(sr, [this, iv](const SDL_MouseButtonEvent&)
				{
					config_.refreshIntervalMs = iv;
					applyConfigToRuntime();
					saveConfig();
				});
			}
			ui::drawSegmented(r, seg, labels, active, hoverIdx, theme_);
		}

		// history range
		y += 52.0f;
		rowLabel(y, "Chart history range", "Time span shown in the temperature chart");
		{
			const ui::Rect seg{right - 380.0f, y + 2.0f, 380.0f, 32.0f};
			std::vector<std::string> labels;
			int active = -1, hoverIdx = -1;
			const int n = static_cast<int>(std::size(kHistoryRanges));
			for (int i = 0; i < n; ++i)
			{
				const int secs = kHistoryRanges[i].seconds;
				labels.emplace_back(secs == 0 ? "All time" : kHistoryRanges[i].label);
				if (historyWindowSec_ == secs) active = i;
				const ui::Rect sr = ui::segmentRect(seg, n, i);
				if (ui::pointInRect(mouseX_, mouseY_, sr)) hoverIdx = i;
				addHit(sr, [this, secs](const SDL_MouseButtonEvent&) { setHistoryWindow(secs); });
			}
			ui::drawSegmented(r, seg, labels, active, hoverIdx, theme_, 11.0f);
		}

		// warning temperature stepper
		y += 52.0f;
		rowLabel(y, "Warning temperature", "CPU, GPU and board sensors; storage drives keep their own limits");
		{
			const float bw = 32.0f;
			const float valW = 76.0f;
			const ui::Rect bPlus{right - bw, y + 2.0f, bw, 32.0f};
			const ui::Rect val{bPlus.x - 6.0f - valW, y + 2.0f, valW, 32.0f};
			const ui::Rect bMinus{val.x - 6.0f - bw, y + 2.0f, bw, 32.0f};
			const bool canDec = config_.warningTempC > kWarningTempMinC;
			const bool canInc = config_.warningTempC < kWarningTempMaxC;
			ui::drawButtonEx(r, bMinus, "-", theme_, ui::ButtonKind::Secondary, canDec && ui::pointInRect(mouseX_, mouseY_, bMinus), 15.0f);
			ui::drawButtonEx(r, bPlus, "+", theme_, ui::ButtonKind::Secondary, canInc && ui::pointInRect(mouseX_, mouseY_, bPlus), 15.0f);
			r.fillRoundRect(ui::toFRect(val), theme_.radiusSmall, theme_.inset);
			r.strokeRoundRect(ui::toFRect(val), theme_.radiusSmall, theme_.border, 1.0f);
			ui::drawTextCentered(r, val, formatTemp(config_.warningTempC), theme_.warn, 13.0f);
			// shift-click steps by 5
			addHit(bMinus, [this](const SDL_MouseButtonEvent&)
			{
				setWarningTemp(config_.warningTempC - ((SDL_GetModState() & SDL_KMOD_SHIFT) ? 5.0 : 1.0));
			});
			addHit(bPlus, [this](const SDL_MouseButtonEvent&)
			{
				setWarningTemp(config_.warningTempC + ((SDL_GetModState() & SDL_KMOD_SHIFT) ? 5.0 : 1.0));
			});
		}

		// toggles
		struct ToggleRow
		{
			const char* title;
			const char* desc;
			bool on;
			std::function<void()> action;
		};
		const ToggleRow toggles[] = {
			{"Monitoring", "Keep polling sensors, also while the window is hidden", monitoringEnabled_, [this]() { setMonitoringEnabled(!monitoringEnabled_); }},
			{"Desktop notifications", "Notify when a sensor reaches its warning or critical level", config_.enableNotifications, [this]()
				{
					config_.enableNotifications = !config_.enableNotifications;
					notifications_.setEnabled(config_.enableNotifications);
					saveConfig();
				}},
			{"Start with system", "Launch SensorWatch minimized to the tray after login", config_.startWithSystem, [this]()
				{
					config_.startWithSystem = !config_.startWithSystem;
					if (config_.startWithSystem) Autostart::enable(execPath_); else Autostart::disable();
					saveConfig();
				}},
		};
		y += 52.0f;
		for (const auto& t : toggles)
		{
			const ui::Rect row{p.x + 12.0f, y - 6.0f, p.w - 24.0f, 46.0f};
			const bool hover = ui::pointInRect(mouseX_, mouseY_, row);
			if (hover)
			{
				r.fillRoundRect(ui::toFRect(row), theme_.radiusSmall, ui::withAlpha(theme_.panelAlt, 160));
			}
			rowLabel(y, t.title, t.desc);
			ui::drawToggle(r, ui::Rect{right - 40.0f, y + 6.0f, 40.0f, 22.0f}, t.on, hover, theme_);
			auto action = t.action;
			addHit(row, [action](const SDL_MouseButtonEvent&) { action(); });
			y += 50.0f;
		}

		// sensor visibility
		y += 6.0f;
		r.fillRect(SDL_FRect{p.x, y, p.w, 1.0f}, theme_.borderSoft);
		y += 16.0f;
		r.drawText("Sensor visibility", x, y, theme_.text, 13.0f);
		const std::string hint = "Unchecked sensors are hidden from the list";
		r.drawText(hint, right - r.textWidth(hint, 11.0f), y + 2.0f, theme_.textDim, 11.0f);
		y += 26.0f;

		const float footerH = 46.0f;
		const ui::Rect vp{p.x + 14.0f, y, p.w - 28.0f, std::max(0.0f, p.y + p.h - footerH - y)};
		settingsListViewport_ = vp;
		auto all = sensors_.all();
		std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a->displayName() < b->displayName(); });
		const float rowH = 32.0f;
		const float contentH = static_cast<float>(all.size()) * rowH;
		settingsMaxScroll_ = std::max(0.0f, contentH - vp.h);
		settingsScrollY_ = std::clamp(settingsScrollY_, 0.0f, settingsMaxScroll_);
		if (vp.h > 0.0f)
		{
			const SDL_Rect clip{static_cast<int>(vp.x), static_cast<int>(vp.y), static_cast<int>(vp.w), static_cast<int>(vp.h)};
			SDL_SetRenderClipRect(r.raw(), &clip);
			hitClipActive_ = true;
			hitClip_ = vp;
			float ly = vp.y - settingsScrollY_;
			const float listW = vp.w - (settingsMaxScroll_ > 0.0f ? 12.0f : 0.0f);
			for (const auto& s : all)
			{
				const ui::Rect rr{vp.x, ly, listW, rowH};
				ly += rowH;
				if (rr.y + rr.h < vp.y || rr.y > vp.y + vp.h)
				{
					continue;
				}
				const bool hover = hovered(rr);
				if (hover)
				{
					r.fillRoundRect(ui::toFRect(rr), theme_.radiusSmall, theme_.panelAlt);
				}
				ui::drawCheckbox(r, ui::Rect{rr.x + 10.0f, rr.y + 7.0f, 18.0f, 18.0f}, s->visible(), hover, theme_);
				const std::string cat = Sensor::categoryName(s->category());
				const float catW = r.textWidth(cat, 11.0f);
				r.drawText(fitText(r, s->displayName(), rr.w - 60.0f - catW, 13.0f), rr.x + 38.0f, rr.y + (rowH - r.textHeight(13.0f)) / 2.0f, s->visible() ? theme_.text : theme_.textDim, 13.0f);
				r.drawText(cat, rr.x + rr.w - 12.0f - catW, rr.y + (rowH - r.textHeight(11.0f)) / 2.0f, theme_.textFaint, 11.0f);
				const std::shared_ptr<Sensor> sensor = s;
				addHit(rr, [this, sensor](const SDL_MouseButtonEvent&)
				{
					sensor->setVisible(!sensor->visible());
					saveConfig();
					rebuildVisibleList();
				});
			}
			hitClipActive_ = false;
			SDL_SetRenderClipRect(r.raw(), nullptr);
			if (settingsMaxScroll_ > 0.0f)
			{
				const float thumbH = std::max(30.0f, vp.h * (vp.h / contentH));
				const float thumbY = vp.y + (settingsScrollY_ / settingsMaxScroll_) * (vp.h - thumbH);
				r.fillRoundRect(SDL_FRect{vp.x + vp.w - 5.0f, vp.y, 5.0f, vp.h}, 2.5f, ui::withAlpha(theme_.border, 90));
				r.fillRoundRect(SDL_FRect{vp.x + vp.w - 5.0f, thumbY, 5.0f, thumbH}, 2.5f, theme_.textFaint);
			}
		}

		// keyboard hints
		r.fillRect(SDL_FRect{p.x, p.y + p.h - footerH, p.w, 1.0f}, theme_.borderSoft);
		const std::pair<const char*, const char*> keys[] = {{"Esc", "close"}, {"F5", "rescan"}, {"R", "reset min/max"}, {"F2", "rename"}, {"F11", "maximize"}};
		float kx = x;
		const float ky = p.y + p.h - footerH + 12.0f;
		for (const auto& [key, desc] : keys)
		{
			const float kw = r.textWidth(key, 11.0f) + 12.0f;
			const SDL_FRect cap{kx, ky, kw, 21.0f};
			r.fillRoundRect(cap, 5.0f, theme_.inset);
			r.strokeRoundRect(cap, 5.0f, theme_.border, 1.0f);
			r.drawText(key, kx + 6.0f, ky + (21.0f - r.textHeight(11.0f)) / 2.0f, theme_.text, 11.0f);
			kx += kw + 6.0f;
			r.drawText(desc, kx, ky + (21.0f - r.textHeight(11.0f)) / 2.0f, theme_.textDim, 11.0f);
			kx += r.textWidth(desc, 11.0f) + 18.0f;
		}
	}

	void App::renderStatusBar()
	{
		ui::Renderer& r = *renderer_;
		const float W = static_cast<float>(windowW_);
		const float H = static_cast<float>(windowH_);
		const float sbW = sidebarWidth(windowW_);
		r.fillRect(SDL_FRect{sbW, H - kStatusH, W - sbW, kStatusH}, theme_.chrome);
		r.fillRect(SDL_FRect{sbW, H - kStatusH, W - sbW, 1.0f}, theme_.borderSoft);
		const float baseline = H - kStatusH / 2.0f + 4.0f;
		const float leftEnd = drawMetaLine(r, sbW + kPad, baseline, {
			{std::to_string(sensors_.all().size()) + " sensors detected", theme_.textDim},
			{"interval " + formatInterval(config_.refreshIntervalMs), theme_.textDim},
			{"history " + historyLabel(historyWindowSec_), theme_.textDim},
		}, theme_.textFaint, 11.0f);

		std::string right = configPath_;
		ui::Color rc = theme_.textFaint;
		if (!statusMessage_.empty())
		{
			const auto age = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - statusMessageTime_).count();
			if (age < 5)
			{
				right = statusMessage_;
				rc = theme_.text;
			}
		}
		right = fitText(r, right, std::min(W * 0.45f, W - kPad - leftEnd - 24.0f), 11.0f);
		r.drawText(right, W - kPad - r.textWidth(right, 11.0f), baseline - r.textAscent(11.0f), rc, 11.0f);
	}

	void App::render()
	{
		hits_.clear();
		hitClipActive_ = false;
		renderer_->clear(theme_.bg);
		hoverBlocked_ = showSettings_;
		renderSidebar();
		renderHeader();
		renderSensorList();
		renderDetailsColumn();
		renderStatusBar();
		hoverBlocked_ = false;
		renderSettingsPanel();
		renderTitleBar();
		renderWindowFrame();
		renderer_->present();
		updateCursor();
	}

	void App::update(float /*dt*/)
	{
		auto now = std::chrono::steady_clock::now();
		if (now - lastTriggerCheck_ > std::chrono::milliseconds(500))
		{
			lastTriggerCheck_ = now;
			std::string trigger = showTriggerPath_;
			std::error_code ec;
			if (!trigger.empty() && fs::exists(trigger, ec))
			{
				fs::remove(trigger, ec);
				toggleWindowVisible(true);
			}
		}

		// update tray tooltip with key temps
		if (tray_.isRunning())
		{
			auto cpu = sensors_.byCategory(SensorCategory::CPU);
			auto gpu = sensors_.byCategory(SensorCategory::GPU);
			std::string tip = "SensorWatch";
			std::string sub;
			for (auto& s : cpu)
			{
				if (s->available())
				{
					sub += "CPU: " + formatTemp(s->current()); break;
				}
			}
			for (auto& s : gpu)
			{
				if (s->available())
				{
					if (!sub.empty())
					{
						sub += "  ";
					}

					sub += "GPU: " + formatTemp(s->current());
					break;
				}
			}
			if (sub.empty())
			{
				sub = "Hardware monitoring";
			}
			tray_.setTooltip(tip, sub);
		}
	}

	int App::run(int argc, char** argv)
	{
		execPath_ = exePathFallback(argc > 0 ? argv[0] : nullptr);
		startMinimized_ = false;
		bool printVersion = false;
		for (int i = 1; i < argc; ++i)
		{
			std::string a = argv[i];
			if (a == "--minimized")
			{
				startMinimized_ = true;
			}
			else if (a == "--version" || a == "-V")
			{
				printVersion = true;
			}
			else if (a == "--help" || a == "-h")
			{
				std::cout << "SensorWatch - native Linux hardware monitoring\n\n"
						<< "Usage: sensorwatch [options]\n"
						<< "  --minimized   Start hidden in tray\n"
						<< "  --version     Show version\n"
						<< "  --help        Show this help\n";
				return 0;
			}
		}
		if (printVersion)
		{
			std::cout << "sensorwatch " << SENSORWATCH_VERSION << "\n";
			return 0;
		}

		// single instance
		SingleInstance inst("sensorwatch");
		if (!inst.acquire())
		{
			inst.notifyExisting();
			std::cout << "SensorWatch is already running. Showing existing window.\n";
			return 0;
		}
		
		initLoggingAndConfig();
		
		if (config_.startWithSystem)
		{
			// keep autostart file in sync with current executable path
			Autostart::enable(execPath_);
		}

		initSensors();
		initSystemIntegration();

		// show trigger file path
		const char* xdg = std::getenv("XDG_RUNTIME_DIR");
		if (xdg && *xdg)
		{
			showTriggerPath_ = std::string(xdg) + "/sensorwatch.show";
		}
		else
		{
			showTriggerPath_ = Config::xdgDataDir() + "/sensorwatch.show";
		}

		if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS))
		{
			Logger::instance().error(std::string("SDL_Init failed: ") + SDL_GetError());
			std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
			return 1;
		}

		window_ = SDL_CreateWindow("SensorWatch", windowW_, windowH_, SDL_WINDOW_RESIZABLE | SDL_WINDOW_BORDERLESS);
		if (!window_)
		{
			Logger::instance().error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
			std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
			return 1;
		}
		SDL_SetWindowMinimumSize(window_, kMinWindowW, kMinWindowH);
		SDL_SetWindowHitTest(window_, [](SDL_Window* win, const SDL_Point* area, void* data) -> SDL_HitTestResult {
			auto* self = static_cast<App*>(data);
			const int w = self->windowW_;
			const int h = self->windowH_;
			const int x = area->x;
			const int y = area->y;
			const bool maximized = (SDL_GetWindowFlags(win) & SDL_WINDOW_MAXIMIZED) != 0;
			if (!maximized)
			{
				const int border = 6;
				const bool left = x < border;
				const bool right = x >= w - border;
				const bool topEdge = y < border;
				const bool bottom = y >= h - border;
				if (topEdge && left) return SDL_HITTEST_RESIZE_TOPLEFT;
				if (topEdge && right) return SDL_HITTEST_RESIZE_TOPRIGHT;
				if (bottom && left) return SDL_HITTEST_RESIZE_BOTTOMLEFT;
				if (bottom && right) return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
				if (left) return SDL_HITTEST_RESIZE_LEFT;
				if (right) return SDL_HITTEST_RESIZE_RIGHT;
				if (bottom) return SDL_HITTEST_RESIZE_BOTTOM;
				if (topEdge) return SDL_HITTEST_RESIZE_TOP;
			}
			const int titleH = static_cast<int>(kTitleH);
			const int buttonsW = static_cast<int>(kWinBtnW * 3.0f);
			if (y >= 0 && y < titleH && x < (w - buttonsW)) return SDL_HITTEST_DRAGGABLE;
			return SDL_HITTEST_NORMAL;
		}, this);
		cursorDefault_ = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
		cursorPointer_ = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
		sdlRenderer_ = SDL_CreateRenderer(window_, nullptr);
		if (!sdlRenderer_)
		{
			Logger::instance().error(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
			std::cerr << "SDL_CreateRenderer failed: " << SDL_GetError() << "\n";
			return 1;
		}
		SDL_SetRenderDrawBlendMode(sdlRenderer_, SDL_BLENDMODE_BLEND);
		renderer_ = std::make_unique<ui::Renderer>(sdlRenderer_);

		if (startMinimized_ || config_.startMinimized)
		{
			toggleWindowVisible(false);
		}
		else
		{
			toggleWindowVisible(true);
		}

		rebuildVisibleList();
		Logger::instance().info("UI initialized");

		Uint64 lastTicks = SDL_GetTicks();
		while (running_)
		{
			SDL_Event e;
			while (SDL_PollEvent(&e))
			{
				handleEvent(e);
			}

			Uint64 nowTicks = SDL_GetTicks();
			float dt = static_cast<float>(nowTicks - lastTicks) / 1000.0f;
			lastTicks = nowTicks;
			dbus_.pump(0);
			update(dt);
			if (windowVisible_)
			{
				maximized_ = (SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) != 0;
				render();
			}
			else
			{
				// avoid busy loop
				SDL_Delay(100);
			}

			// cap frame rate
			if (windowVisible_)
			{
				SDL_Delay(16);
			}
		}
		saveConfig();
		return 0;
	}
}
