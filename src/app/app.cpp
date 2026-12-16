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
#include <thread>
#include <iostream>
#include <csignal>

namespace sensorwatch
{
	namespace fs = std::filesystem;
	namespace
	{
		struct DetailsRenameRects
		{
			ui::Rect info;
			ui::Rect renameBtn;
			ui::Rect inputBox;
			ui::Rect saveBtn;
			ui::Rect cancelBtn;
			ui::Rect resetBtn;
		};

		DetailsRenameRects detailsRenameRects(int windowW, int windowH)
		{
			const float left = static_cast<float>(windowW) - 430.0f;
			const float top = 106.0f;
			const float w = 410.0f;
			const float h = 320.0f;
			DetailsRenameRects out;
			out.info = ui::Rect{left, top + h + 10.0f, w, static_cast<float>(windowH) - (top + h + 20.0f) - 30.0f};
			out.renameBtn = ui::Rect{out.info.x + out.info.w - 98.0f, out.info.y + 8.0f, 88.0f, 30.0f};
			out.inputBox = ui::Rect{out.info.x + 10.0f, out.info.y + 42.0f, out.info.w - 20.0f, 30.0f};
			const float by = out.info.y + 80.0f;
			out.saveBtn = ui::Rect{out.info.x + 10.0f, by, 84.0f, 32.0f};
			out.cancelBtn = ui::Rect{out.info.x + 102.0f, by, 84.0f, 32.0f};
			out.resetBtn = ui::Rect{out.info.x + 194.0f, by, 90.0f, 32.0f};
			return out;
		}

		float detailsHistoryButtonsY(const std::shared_ptr<Sensor>& sensor, const ui::Rect& info, bool renaming, const std::string& renameId)
		{
			float yy = info.y + 40.0f;
			if (renaming && renameId == sensor->id())
			{
				yy = info.y + 124.0f;
			}
			else
			{
				yy += 24.0f;
			}
			yy += 20.0f; // ID
			yy += 20.0f; // Source
			yy += 20.0f; // Category
			yy += 22.0f; // Current
			yy += 20.0f; // Min
			yy += 20.0f; // Max
			if (sensor->warningThreshold())
			{
				yy += 20.0f;
			}
			if (sensor->criticalThreshold())
			{
				yy += 20.0f;
			}
			yy += 8.0f;
			yy += 22.0f;
			return yy;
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
		monitor_ = std::make_unique<Monitor>(sensors_);
		monitor_->setIntervalMs(config_.refreshIntervalMs);
		monitor_->setHistoryWindowSeconds(config_.historyMinutesDefault * 60);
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
		std::snprintf(buf, sizeof(buf), "%.1f C", v);
		return std::string(buf);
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

	void App::rebuildVisibleList()
	{
		visibleRows_.clear();
		std::vector<std::shared_ptr<Sensor>> list;
		if (showAll_)
		{
			list = sensors_.all();
		}
		else
		{
			list = sensors_.byCategory(selectedCategory_);
		}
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
		for (auto& s : list)
		{
			if (!s)
			{
				continue;
			}
			if (!s->visible() && !showSettings_)
			{
				continue; // hide hidden unless settings mode
			}
			UiSensorRow row; row.sensor = s;
			visibleRows_.push_back(row);
		}
		if (selectedSensorId_.empty() && !visibleRows_.empty())
		{
			selectedSensorId_ = visibleRows_.front().sensor->id();
		}
	}

	float App::maxSensorScroll() const
	{
		const float top = 106.0f;
		const float listH = static_cast<float>(windowH_) - top - 40.0f;
		const float viewportH = std::max(1.0f, listH - 40.0f);
		const float cardH = 74.0f;
		const float cardGap = 8.0f;
		const std::size_t n = visibleRows_.size();
		const float contentH = (n > 0) ? (static_cast<float>(n) * cardH + static_cast<float>(n - 1) * cardGap) : 0.0f;
		return std::max(0.0f, contentH - viewportH);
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
			statusMessage_ = "Sensor renamed: " + sensor->displayName();
			statusMessageTime_ = std::chrono::steady_clock::now();
		}
		cancelRenameSensor();
	}

	void App::handleEvent(const SDL_Event& e)
	{
		if (e.type == SDL_EVENT_QUIT)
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
		else if (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
		{
			if (config_.showTray) toggleWindowVisible(false);
			else running_ = false;
		}
		else if (e.type == SDL_EVENT_WINDOW_RESIZED)
		{
			windowW_ = e.window.data1;
			windowH_ = e.window.data2;
		}
		else if (e.type == SDL_EVENT_MOUSE_MOTION)
		{
			mouseX_ = e.motion.x;
			mouseY_ = e.motion.y;
		}
		else if (e.type == SDL_EVENT_MOUSE_WHEEL)
		{
			if (!showSettings_)
			{
				scrollY_ = std::clamp(scrollY_ - e.wheel.y * 30.0f, 0.0f, maxSensorScroll());
			}
		}
		else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
		{
			if (e.button.button == SDL_BUTTON_LEFT)
			{
				mouseDown_ = true;
				float mx = e.button.x;
				float my = e.button.y;

				// sidebar categories
				float sx = 12, sy = 110;
				float sw = 186, sh = 38;
				struct CatBtn { const char* name; SensorCategory cat; bool all; };
				std::vector<CatBtn> cats =
				{
					{"Overview", SensorCategory::Other, true},
					{"CPU", SensorCategory::CPU, false},
					{"GPU", SensorCategory::GPU, false},
					{"Storage", SensorCategory::Storage, false},
					{"Motherboard", SensorCategory::Motherboard, false},
					{"Other Sensors", SensorCategory::Other, false},
				};
				for (size_t i = 0; i < cats.size(); ++i)
				{
					ui::Rect r{sx, sy + i * (sh + 8), sw, sh};
					if (ui::pointInRect(mx, my, r))
					{
						showAll_ = cats[i].all;
						selectedCategory_ = cats[i].cat;
						scrollY_ = 0;
						rebuildVisibleList();
						return;
					}
				}

				// title bar window controls
				const ui::Rect bMin{(float)windowW_ - 96.0f, 0.0f, 48.0f, 40.0f};
				const ui::Rect bClose{(float)windowW_ - 48.0f, 0.0f, 48.0f, 40.0f};
				if (ui::pointInRect(mx, my, bMin))
				{
					SDL_MinimizeWindow(window_);
					return;
				}
				if (ui::pointInRect(mx, my, bClose))
				{
					if (config_.showTray) toggleWindowVisible(false);
					else running_ = false;
					return;
				}

				// top bar buttons
				ui::Rect bRefresh{(float)windowW_ - 430.0f, 50.0f, 126.0f, 36.0f};
				ui::Rect bReset{(float)windowW_ - 294.0f, 50.0f, 136.0f, 36.0f};
				ui::Rect bSettings{(float)windowW_ - 148.0f, 50.0f, 126.0f, 36.0f};
				if (ui::pointInRect(mx, my, bRefresh))
				{
					cancelRenameSensor();
					sensors_.discover();
					sensors_.applyConfigs(config_.sensors);
					statusMessage_ = "Sensors refreshed";
					statusMessageTime_ = std::chrono::steady_clock::now();
					rebuildVisibleList();
					return;
				}
				if (ui::pointInRect(mx, my, bReset))
				{
					sensors_.resetMinMaxAll();
					statusMessage_ = "Min/Max reset";
					statusMessageTime_ = std::chrono::steady_clock::now();
					return;
				}
				if (ui::pointInRect(mx, my, bSettings))
				{
					cancelRenameSensor();
					showSettings_ = !showSettings_;
					rebuildVisibleList();
					return;
				}

				// settings panel interactions
				if (showSettings_)
				{
					float px = 230.0f, py = 116.0f, pw = (float)windowW_ - 260.0f;
					// interval buttons
					std::vector<int> intervals = {500,1000,2000,5000,10000};
					float bx = px + 20;
					float by = py + 70;
					for (int iv : intervals)
					{
						ui::Rect r{bx, by, 84, 36};
						if (ui::pointInRect(mx, my, r))
						{
							config_.refreshIntervalMs = iv; applyConfigToRuntime(); saveConfig(); return;
						}
						bx += 92;
					}
					// history window
					std::vector<int> hws = {5,15,30,60};
					bx = px + 20; by = py + 132;
					for (int hw : hws)
					{
						ui::Rect r{bx, by, 46, 26};
						if (ui::pointInRect(mx, my, r))
						{
							historyWindowSec_ = hw * 60; if (monitor_) monitor_->setHistoryWindowSeconds(historyWindowSec_); config_.historyMinutesDefault = hw; saveConfig(); return;
						}
						bx += 52;
					}
					// toggles
					ui::Rect tMon{px+20, py+188, 240, 36};
					if (ui::pointInRect(mx, my, tMon))
					{
						monitoringEnabled_ = !monitoringEnabled_; if (monitor_) monitor_->setPaused(!monitoringEnabled_); return;
					}
					ui::Rect tNotif{px+272, py+188, 240, 36};
					if (ui::pointInRect(mx, my, tNotif))
					{
						config_.enableNotifications = !config_.enableNotifications; notifications_.setEnabled(config_.enableNotifications); saveConfig(); return;
					}
					ui::Rect tAuto{px+20, py+232, 280, 36};
					if (ui::pointInRect(mx, my, tAuto))
					{
						config_.startWithSystem = !config_.startWithSystem;
						if (config_.startWithSystem) Autostart::enable(execPath_); else Autostart::disable();
						saveConfig(); return;
					}

					// per-sensor visibility toggles (simple list)
					float listY = py + 280;
					float rowH = 24;
					int i = 0;
					auto all = sensors_.all();
					std::sort(all.begin(), all.end(), [](auto& a, auto& b){ return a->displayName() < b->displayName(); });
					for (auto& s : all)
					{
						ui::Rect rr{px + 20, listY + i * rowH - scrollY_*0.0f, pw - 40, rowH - 2};
						// only in panel bounds
						if (rr.y > py + 260 && rr.y < py + pw - 20) { /* noop */ }
						// compute with local scroll inside settings not implemented; simple fixed window
						if (i > 18) break;
						if (ui::pointInRect(mx, my, rr))
						{
							s->setVisible(!s->visible());
							saveConfig();
							rebuildVisibleList();
							return;
						}
						++i;
					}
				}

				// details panel interactions
				if (!showSettings_)
				{
					auto selectedSensor = sensors_.findById(selectedSensorId_);
					if (selectedSensor)
					{
						const DetailsRenameRects dr = detailsRenameRects(windowW_, windowH_);
						if (renamingSensor_ && renameSensorId_ == selectedSensor->id())
						{
							if (ui::pointInRect(mx, my, dr.saveBtn))
							{
								commitRenameSensor();
								return;
							}
							if (ui::pointInRect(mx, my, dr.cancelBtn))
							{
								cancelRenameSensor();
								return;
							}
							if (ui::pointInRect(mx, my, dr.resetBtn))
							{
								selectedSensor->setDisplayName("");
								saveConfig();
								rebuildVisibleList();
								statusMessage_ = "Sensor name reset to default";
								statusMessageTime_ = std::chrono::steady_clock::now();
								cancelRenameSensor();
								return;
							}
							if (ui::pointInRect(mx, my, dr.inputBox))
							{
								return;
							}
						}
						else if (ui::pointInRect(mx, my, dr.renameBtn))
						{
							beginRenameSensor(selectedSensor);
							return;
						}

						const float by = detailsHistoryButtonsY(selectedSensor, dr.info, renamingSensor_, renameSensorId_);
						std::vector<int> hws = {5,15,30,60};
						float bx = dr.info.x + 10.0f;
						for (int hw : hws)
						{
							ui::Rect b{bx, by, 42.0f, 24.0f};
							if (ui::pointInRect(mx, my, b))
							{
								historyWindowSec_ = hw * 60;
								if (monitor_)
								{
									monitor_->setHistoryWindowSeconds(historyWindowSec_);
								}
								config_.historyMinutesDefault = hw;
								saveConfig();
								return;
							}
							bx += 48.0f;
						}
					}
				}

				// sensor cards
				for (auto& row : visibleRows_)
				{
					if (ui::pointInRect(mx, my, row.cardRect))
					{
						selectedSensorId_ = row.sensor->id();
						ui::Rect visBox{row.cardRect.x + row.cardRect.w - 28, row.cardRect.y + 8, 18, 18};
						if (ui::pointInRect(mx, my, visBox))
						{
							cancelRenameSensor();
							row.sensor->setVisible(!row.sensor->visible());
							saveConfig();
							rebuildVisibleList();
						}
						else if (e.button.clicks >= 2)
						{
							beginRenameSensor(row.sensor);
						}
						else if (renamingSensor_ && renameSensorId_ != row.sensor->id())
						{
							cancelRenameSensor();
						}
						return;
					}
				}
				if (renamingSensor_)
				{
					cancelRenameSensor();
				}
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
					showSettings_ = false; rebuildVisibleList();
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
			else if (e.key.key == SDLK_R)
			{
				sensors_.resetMinMaxAll();
			}
			else if (e.key.key == SDLK_F5)
			{
				sensors_.discover();
				sensors_.applyConfigs(config_.sensors);
				rebuildVisibleList();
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
				monitoringEnabled_ = !monitoringEnabled_;
				if (monitor_)
				{
					monitor_->setPaused(!monitoringEnabled_);
				}
				statusMessage_ = monitoringEnabled_ ? "Monitoring enabled" : "Monitoring paused";
				statusMessageTime_ = std::chrono::steady_clock::now();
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

	void App::renderSidebar()
	{
		ui::Renderer& r = *renderer_;
		SDL_FRect side{0, 40, 210, (float)windowH_ - 40.0f};
		r.fillRect(side, ui::Color{22, 25, 31, 255});
		r.drawLine(210, 40, 210, (float)windowH_, theme_.border);
		r.drawText("SensorWatch", 20, 54, theme_.text, 20.0f);
		r.drawText("Hardware Monitor", 20, 77, theme_.textDim, 11.0f);
		float sx = 12, sy = 110;
		float sw = 186, sh = 38;
		struct CatBtn
		{
			const char* name; SensorCategory cat; bool all;
		};
		std::vector<CatBtn> cats =
		{
			{"Overview", SensorCategory::Other, true},
			{"CPU", SensorCategory::CPU, false},
			{"GPU", SensorCategory::GPU, false},
			{"Storage", SensorCategory::Storage, false},
			{"Motherboard", SensorCategory::Motherboard, false},
			{"Other Sensors", SensorCategory::Other, false},
		};
		for (size_t i = 0; i < cats.size(); ++i)
		{
			bool active = (cats[i].all ? showAll_ : (!showAll_ && selectedCategory_ == cats[i].cat));
			ui::Rect rr{sx, sy + i * (sh + 8), sw, sh};
			ui::drawButton(r, rr, cats[i].name, theme_, ui::pointInRect(mouseX_, mouseY_, rr), active);
		}

		// Footer
		std::string ver = std::string("v") + SENSORWATCH_VERSION;
		r.drawText(ver, 20, (float)windowH_ - 52, theme_.textDim, 11.0f);
		r.drawText(monitoringEnabled_ ? "Monitoring: ON" : "Monitoring: OFF", 20, (float)windowH_ - 30, monitoringEnabled_ ? theme_.good : theme_.warn, 11.0f);
	}

	void App::renderTopBar()
	{
		ui::Renderer& r = *renderer_;
		SDL_FRect titleBar{0, 0, (float)windowW_, 40};
		r.fillRect(titleBar, ui::Color{20, 23, 29, 255});
		r.drawLine(0, 40, (float)windowW_, 40, theme_.border);
		r.drawText("SensorWatch", 16, 7, theme_.text, 18.0f);
		r.drawText("Linux Hardware Monitor", 138, 12, theme_.textDim, 11.0f);

		const ui::Rect bMin{(float)windowW_ - 96.0f, 0.0f, 48.0f, 40.0f};
		const ui::Rect bClose{(float)windowW_ - 48.0f, 0.0f, 48.0f, 40.0f};
		const bool minHover = ui::pointInRect(mouseX_, mouseY_, bMin);
		const bool closeHover = ui::pointInRect(mouseX_, mouseY_, bClose);
		SDL_FRect minFr{bMin.x, bMin.y, bMin.w, bMin.h};
		SDL_FRect closeFr{bClose.x, bClose.y, bClose.w, bClose.h};
		r.fillRect(minFr, minHover ? ui::Color{52, 58, 70, 255} : ui::Color{20, 23, 29, 255});
		r.fillRect(closeFr, closeHover ? ui::Color{196, 64, 64, 255} : ui::Color{20, 23, 29, 255});
		r.drawText("-", bMin.x + 20.0f, bMin.y + 4.0f, theme_.text, 24.0f);
		r.drawText("x", bClose.x + 19.0f, bClose.y + 5.0f, closeHover ? ui::Color{255,255,255,255} : theme_.text, 21.0f);

		SDL_FRect top{210, 40, (float)windowW_ - 210, 56};
		r.fillRect(top, ui::Color{24, 27, 33, 255});
		r.drawLine(210, 96, (float)windowW_, 96, theme_.border);
		std::string title = showAll_ ? "Overview" : std::string(Sensor::categoryName(selectedCategory_)) + " Sensors";
		r.drawText(title, 230, 54, theme_.text, 22.0f);
		ui::Rect bRefresh{(float)windowW_ - 430.0f, 50.0f, 126.0f, 36.0f};
		ui::Rect bReset{(float)windowW_ - 294.0f, 50.0f, 136.0f, 36.0f};
		ui::Rect bSettings{(float)windowW_ - 148.0f, 50.0f, 126.0f, 36.0f};
		ui::drawButton(r, bRefresh, "Refresh", theme_, ui::pointInRect(mouseX_, mouseY_, bRefresh), false);
		ui::drawButton(r, bReset, "Reset Min/Max", theme_, ui::pointInRect(mouseX_, mouseY_, bReset), false);
		ui::drawButton(r, bSettings, showSettings_ ? "Close Settings" : "Settings", theme_, ui::pointInRect(mouseX_, mouseY_, bSettings), showSettings_);
	}

	void App::renderSensorList()
	{
		ui::Renderer& r = *renderer_;
		const float left = 220.0f;
		const float top = 106.0f;
		const float rightPanelW = 420.0f;
		const float listW = (float)windowW_ - left - rightPanelW - 30.0f;
		const float listH = (float)windowH_ - top - 40.0f;

		// panel background
		ui::drawPanel(r, ui::Rect{left, top, listW, listH}, theme_, false);
		r.drawText("Sensors", left + 10, top + 6, theme_.textDim, 12.0f);

		SDL_Rect clip{(int)left + 1, (int)top + 28, (int)listW - 2, (int)listH - 30};
		SDL_SetRenderClipRect(r.raw(), &clip);

		const float cardH = 74.0f;
		const float cardGap = 8.0f;
		visibleRows_.clear();
		std::vector<std::shared_ptr<Sensor>> list;
		if (showAll_)
		{
			list = sensors_.all();
		}
		else
		{
			list = sensors_.byCategory(selectedCategory_);
		}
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
		std::vector<std::shared_ptr<Sensor>> visibleList;
		visibleList.reserve(list.size());
		for (auto& s : list)
		{
			if (!s)
			{
				continue;
			}
			if (!s->visible() && !showSettings_)
			{
				continue;
			}
			visibleList.push_back(s);
		}
		const std::size_t nCards = visibleList.size();
		contentHeight_ = (nCards > 0) ? (static_cast<float>(nCards) * cardH + static_cast<float>(nCards - 1) * cardGap) : 0.0f;
		const float viewportH = std::max(1.0f, listH - 40.0f);
		const float maxScroll = std::max(0.0f, contentHeight_ - viewportH);
		scrollY_ = std::clamp(scrollY_, 0.0f, maxScroll);

		float y = top + 32 - scrollY_;
		for (auto& s : visibleList)
		{
			ui::Rect card{left + 10, y, listW - 20, cardH};
			UiSensorRow row; row.sensor = s; row.cardRect = card;
			visibleRows_.push_back(row);
			bool selected = (s->id() == selectedSensorId_);
			ui::drawPanel(r, card, theme_, selected);
			auto st = s->status();
			ui::Color sc = statusColor(st);
			SDL_FRect dot{card.x + 10, card.y + 12, 10, 10};
			r.fillRect(dot, sc);
			ui::Rect visBox{card.x + card.w - 28, card.y + 8, 18, 18};
			std::string cur = s->available() ? formatTemp(s->current()) : "Unavailable";
			const float curW = r.textWidth(cur, 22.0f);
			const float rightEdge = visBox.x - 14.0f;
			const float curX = std::max(card.x + 28.0f, rightEdge - curW);
			r.drawText(cur, curX, card.y + 8, sc, 22.0f);
			const float maxLeftW = curX - (card.x + 28.0f) - 12.0f;
			const bool editingThis = (renamingSensor_ && s->id() == renameSensorId_);
			const std::string cardTitle = editingThis ? renameBuffer_ : s->displayName();
			r.drawText(fitText(r, cardTitle, maxLeftW, 15.0f), card.x + 28, card.y + 8, editingThis ? theme_.accent : theme_.text, 15.0f);
			std::string sourceLine = std::string(Sensor::categoryName(s->category())) + " | " + s->source();
			r.drawText(fitText(r, sourceLine, maxLeftW, 11.0f), card.x + 28, card.y + 30, theme_.textDim, 11.0f);
			std::string statusLine = std::string("Status: ") + statusText(st);
			const float statusW = r.textWidth(statusLine, 12.0f);
			const float statusX = std::max(card.x + 28.0f, rightEdge - statusW);
			r.drawText(statusLine, statusX, card.y + 50, sc, 12.0f);
			std::string minmax = "MIN: " + (s->hasValue() ? formatTemp(s->minValue()) : "--") + "   MAX: " + (s->hasValue() ? formatTemp(s->maxValue()) : "--");
			const float maxMinMaxW = statusX - (card.x + 28.0f) - 12.0f;
			r.drawText(fitText(r, minmax, maxMinMaxW, 12.0f), card.x + 28, card.y + 50, theme_.textDim, 12.0f);
			SDL_FRect vb{visBox.x, visBox.y, visBox.w, visBox.h};
			r.fillRect(vb, ui::Color{20,22,28,255});
			r.drawRect(vb, theme_.border);
			if (s->visible())
			{
				SDL_FRect inner{visBox.x+4, visBox.y+4, visBox.w-8, visBox.h-8};
				r.fillRect(inner, theme_.accent);
			}
			y += cardH + cardGap;
		}

		SDL_SetRenderClipRect(r.raw(), nullptr);

		// scrollbar
		if (maxScroll > 0.0f)
		{
			float trackX = left + listW - 8;
			float trackY = top + 30;
			float trackH = listH - 34;
			SDL_FRect track{trackX, trackY, 4, trackH};
			r.fillRect(track, ui::Color{45,48,56,255});
			float visibleRatio = viewportH / contentHeight_;
			float thumbH = std::max(30.0f, trackH * visibleRatio);
			float thumbY = trackY + (scrollY_ / maxScroll) * (trackH - thumbH);
			SDL_FRect thumb{trackX, thumbY, 4, thumbH};
			r.fillRect(thumb, theme_.accent);
		}
	}

	void App::renderHistoryPanel()
	{
		ui::Renderer& r = *renderer_;
		const float left = (float)windowW_ - 430.0f;
		const float top = 106.0f;
		const float w = 410.0f;
		const float h = 320.0f;
		std::shared_ptr<Sensor> sensor = sensors_.findById(selectedSensorId_);
		std::vector<HistorySample> samples;
		std::string label = "Temperature History";
		double warn = 0, crit = 0;
		if (sensor)
		{
			samples = monitor_ ? monitor_->historyFor(sensor->id()) : std::vector<HistorySample>{};
			label = sensor->displayName();
			if (sensor->warningThreshold())
			{
				warn = *sensor->warningThreshold();
			}
			if (sensor->criticalThreshold())
			{
				crit = *sensor->criticalThreshold();
			}
		}
		ui::drawTemperatureChart(r, ui::Rect{left, top, w, h}, samples, theme_, warn, crit, label);

		// info panel below
		const DetailsRenameRects dr = detailsRenameRects(windowW_, windowH_);
		const ui::Rect& info = dr.info;
		ui::drawPanel(r, info, theme_);
		r.drawText("Details", info.x + 10, info.y + 8, theme_.textDim, 13.0f);
		if (sensor)
		{
			float yy = info.y + 40;
			if (renamingSensor_ && renameSensorId_ == sensor->id())
			{
				SDL_FRect ib{dr.inputBox.x, dr.inputBox.y, dr.inputBox.w, dr.inputBox.h};
				r.fillRect(ib, ui::Color{18, 20, 26, 255});
				r.drawRect(ib, theme_.accent);
				const bool showCursor = ((SDL_GetTicks() / 500) % 2) == 0;
				std::string shown = renameBuffer_;
				const float maxInputW = dr.inputBox.w - 16.0f;
				while (!shown.empty() && r.textWidth(shown + "|", 13.0f) > maxInputW)
				{
					std::size_t advance = 1;
					while (advance < shown.size() && (static_cast<unsigned char>(shown[advance]) & 0xC0) == 0x80)
					{
						++advance;
					}
					shown.erase(0, advance);
				}
				if (showCursor)
				{
					shown.push_back('|');
				}
				const float ty = dr.inputBox.y + (dr.inputBox.h - r.textHeight(13.0f)) / 2.0f;
				r.drawText(shown, dr.inputBox.x + 8.0f, ty, theme_.text, 13.0f);
				ui::drawButton(r, dr.saveBtn, "Save", theme_, ui::pointInRect(mouseX_, mouseY_, dr.saveBtn), true);
				ui::drawButton(r, dr.cancelBtn, "Cancel", theme_, ui::pointInRect(mouseX_, mouseY_, dr.cancelBtn), false);
				ui::drawButton(r, dr.resetBtn, "Default", theme_, ui::pointInRect(mouseX_, mouseY_, dr.resetBtn), false);
				yy = info.y + 124.0f;
			}
			else
			{
				ui::drawButton(r, dr.renameBtn, "Rename", theme_, ui::pointInRect(mouseX_, mouseY_, dr.renameBtn), false);
				r.drawText(fitText(r, std::string("Name: ") + sensor->displayName(), info.w - 20.0f, 12.0f), info.x + 10, yy, theme_.text, 12.0f);
				yy += 24;
			}
			r.drawText(fitText(r, std::string("ID: ") + sensor->id(), info.w - 20.0f, 11.0f), info.x + 10, yy, theme_.textDim, 11.0f); yy += 20;
			r.drawText(std::string("Source: ") + sensor->source(), info.x + 10, yy, theme_.textDim, 11.0f); yy += 20;
			r.drawText(std::string("Category: ") + Sensor::categoryName(sensor->category()), info.x + 10, yy, theme_.textDim, 11.0f); yy += 20;
			r.drawText(std::string("Current: ") + (sensor->available() ? formatTemp(sensor->current()) : "Unavailable"), info.x + 10, yy, theme_.text, 13.0f); yy += 22;
			r.drawText(std::string("Min: ") + (sensor->hasValue() ? formatTemp(sensor->minValue()) : "--"), info.x + 10, yy, theme_.text, 12.0f); yy += 20;
			r.drawText(std::string("Max: ") + (sensor->hasValue() ? formatTemp(sensor->maxValue()) : "--"), info.x + 10, yy, theme_.text, 12.0f); yy += 20;
			if (sensor->warningThreshold())
			{
				r.drawText(std::string("Warning: ") + formatTemp(*sensor->warningThreshold()), info.x + 10, yy, theme_.warn, 12.0f); yy += 20;
			}
			if (sensor->criticalThreshold())
			{
				r.drawText(std::string("Critical: ") + formatTemp(*sensor->criticalThreshold()), info.x + 10, yy, theme_.crit, 12.0f); yy += 20;
			}
			yy += 8;
			r.drawText("History range:", info.x + 10, yy, theme_.textDim, 12.0f); yy += 22;
			std::vector<int> hws = {5,15,30,60};
			float bx = info.x + 10;
			for (int hw : hws)
			{
				ui::Rect b{bx, yy, 42, 24};
				bool active = (historyWindowSec_ == hw*60);
				ui::drawButton(r, b, std::to_string(hw) + "m", theme_, ui::pointInRect(mouseX_, mouseY_, b), active);
				bx += 48;
			}
		}
		else
		{
			r.drawText("Select a sensor to view details.", info.x + 10, info.y + 36, theme_.textDim, 12.0f);
		}
	}

	void App::renderSettingsPanel()
	{
		if (!showSettings_)
		{
			return;
		}
		ui::Renderer& r = *renderer_;
		SDL_FRect overlay{210, 96, (float)windowW_ - 210, (float)windowH_ - 96};
		r.fillRect(overlay, ui::Color{0,0,0,120});
		ui::Rect panel{230, 116, (float)windowW_ - 260, (float)windowH_ - 156};
		ui::drawPanel(r, panel, theme_, false);
		r.drawText("Settings", panel.x + 20, panel.y + 14, theme_.text, 22.0f);
		r.drawText("Refresh interval:", panel.x + 20, panel.y + 56, theme_.textDim, 12.0f);
		std::vector<int> intervals = {500,1000,2000,5000,10000};
		float bx = panel.x + 20;
		float by = panel.y + 70;
		for (int iv : intervals)
		{
			ui::Rect b{bx, by, 84, 36};
			bool active = (config_.refreshIntervalMs == iv);
			char label[32]; if (iv % 1000 == 0) std::snprintf(label,sizeof(label),"%ds", iv/1000); else std::snprintf(label,sizeof(label),"%dms", iv);
			ui::drawButton(r, b, label, theme_, ui::pointInRect(mouseX_, mouseY_, b), active);
			bx += 92;
		}

		r.drawText("History window:", panel.x + 20, panel.y + 120, theme_.textDim, 12.0f);
		std::vector<int> hws = {5,15,30,60};
		bx = panel.x + 20; by = panel.y + 132;
		for (int hw : hws)
		{
			ui::Rect b{bx, by, 46, 26};
			bool active = (historyWindowSec_ == hw*60);
			ui::drawButton(r, b, std::to_string(hw) + "m", theme_, ui::pointInRect(mouseX_, mouseY_, b), active);
			bx += 52;
		}

		ui::Rect tMon{panel.x+20, panel.y+188, 240, 36};
		ui::drawButton(r, tMon, monitoringEnabled_ ? "Monitoring: ON" : "Monitoring: OFF", theme_, ui::pointInRect(mouseX_, mouseY_, tMon), monitoringEnabled_);
		ui::Rect tNotif{panel.x+272, panel.y+188, 240, 36};
		ui::drawButton(r, tNotif, config_.enableNotifications ? "Notifications: ON" : "Notifications: OFF", theme_, ui::pointInRect(mouseX_, mouseY_, tNotif), config_.enableNotifications);
		ui::Rect tAuto{panel.x+20, panel.y+232, 280, 36};
		ui::drawButton(r, tAuto, config_.startWithSystem ? "Start with system: ON" : "Start with system: OFF", theme_, ui::pointInRect(mouseX_, mouseY_, tAuto), config_.startWithSystem);

		r.drawText("Sensor visibility (click to toggle):", panel.x + 20, panel.y + 268, theme_.textDim, 12.0f);
		auto all = sensors_.all();
		std::sort(all.begin(), all.end(), [](auto& a, auto& b)
		{
			return a->displayName() < b->displayName();
		});
		float ly = panel.y + 282;
		int shown = 0;
		for (auto& s : all)
		{
			if (shown >= 18)
			{
				r.drawText("... more sensors available in config", panel.x + 20, ly, theme_.textDim, 11.0f); break;
			}
			ui::Rect rr{panel.x + 20, ly, panel.w - 40, 22};
			SDL_FRect bg{rr.x, rr.y, rr.w, rr.h};
			r.fillRect(bg, (shown % 2 == 0) ? ui::Color{30,33,40,255} : ui::Color{26,29,35,255});
			ui::Rect box{rr.x + 4, rr.y + 3, 16, 16};
			SDL_FRect vb{box.x, box.y, box.w, box.h};
			r.fillRect(vb, ui::Color{18,20,24,255});
			r.drawRect(vb, theme_.border);
			if (s->visible())
			{
				SDL_FRect in{box.x+3, box.y+3, box.w-6, box.h-6}; r.fillRect(in, theme_.accent);
			}
			std::string name = s->displayName();
			if (name.size() > 52)
			{
				name = name.substr(0, 49) + "...";
			}
			r.drawText(name, rr.x + 28, rr.y + 3, s->visible() ? theme_.text : theme_.textDim, 12.0f);
			r.drawText(Sensor::categoryName(s->category()), rr.x + rr.w - 120, rr.y + 3, theme_.textDim, 11.0f);
			ly += 22;
			shown++;
		}
		r.drawText("Esc: close settings   F5: rescan sensors   R: reset min/max", panel.x + 20, panel.y + panel.h - 26, theme_.textDim, 11.0f);
	}

	void App::renderStatusBar()
	{
		ui::Renderer& r = *renderer_;
		SDL_FRect bar{210, (float)windowH_ - 28, (float)windowW_ - 210, 28};
		r.fillRect(bar, ui::Color{24, 27, 33, 255});
		r.drawLine(210, (float)windowH_ - 28, (float)windowW_, (float)windowH_ - 28, theme_.border);
		std::string left = "Sensors: " + std::to_string(sensors_.all().size()) + "   Interval: " + std::to_string(config_.refreshIntervalMs) + " ms";
		r.drawText(left, 220, (float)windowH_ - 20, theme_.textDim, 11.0f);
		std::string right = "Config: " + configPath_;
		if (!statusMessage_.empty())
		{
			auto age = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - statusMessageTime_).count();
			if (age < 5)
			{
				right = statusMessage_;
			}
		}
		r.drawText(right, std::max(220.0f, (float)windowW_ - r.textWidth(right, 11.0f) - 12), (float)windowH_ - 20, theme_.textDim, 11.0f);
	}

	void App::render()
	{
		renderer_->clear(theme_.bg);
		renderSidebar();
		renderTopBar();
		renderSensorList();
		renderHistoryPanel();
		renderSettingsPanel();
		renderStatusBar();
		renderer_->present();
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
		SDL_SetWindowHitTest(window_, [](SDL_Window* /*win*/, const SDL_Point* area, void* data) -> SDL_HitTestResult {
			auto* self = static_cast<App*>(data);
			const int w = self->windowW_;
			const int h = self->windowH_;
			const int x = area->x;
			const int y = area->y;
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
			const int titleH = 40;
			const int buttonsW = 96;
			if (y >= 0 && y < titleH && x < (w - buttonsW)) return SDL_HITTEST_DRAGGABLE;
			return SDL_HITTEST_NORMAL;
		}, this);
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
