/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "platform/win/integration_win.h"

#include "base/platform/win/base_windows_winrt.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "core/core_telega_menu.h"
#include "core/core_telega_preferences.h"
#include "core/launcher.h"
#include "core/sandbox.h"
#include "lang/lang_keys.h"
#include "lang/lang_instance.h"
#include "platform/win/windows_app_user_model_id.h"
#include "platform/win/windows_taskbar_buttons.h"
#include "platform/win/tray_win.h"
#include "platform/win/wallet_protection_win.h"
#include "platform/platform_integration.h"
#include "platform/platform_specific.h"
#include "mainwindow.h"
#include "tray.h"
#include "window/window_controller.h"


#include <QtCore/QAbstractNativeEventFilter>
#include <private/qguiapplication_p.h>

#include <propvarutil.h>
#include <propkey.h>

namespace Platform {
namespace {

constexpr auto kPowerBroadcastDebounce = crl::time(1000);

} // namespace

void WindowsIntegration::init() {
	RegisterWalletProtectionProvider();
	_powerBroadcastTimer.setCallback([=] {
		if (_powerState == PowerState::SuspendNotified) {
			_powerState = PowerState::SuspendSettled;
		} else if (_powerState == PowerState::AutomaticResumeNotified) {
			_powerState = PowerState::AutomaticResumeSettled;
		} else if (_powerState == PowerState::UserResumeNotified) {
			_powerState = PowerState::Awake;
		}
	});
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
	using namespace QNativeInterface::Private;
	const auto native = qApp->nativeInterface<QWindowsApplication>();
	if (native) {
		native->setHasBorderInFullScreenDefault(true);
	}
#endif // Qt >= 6.5.0
	QCoreApplication::instance()->installNativeEventFilter(this);
	_taskbarCreatedMsgId = RegisterWindowMessage(L"TaskbarButtonCreated");
}

WindowsIntegration::~WindowsIntegration() = default;

ITaskbarList3 *WindowsIntegration::taskbarList() const {
	return _taskbarList.get();
}

WindowsIntegration &WindowsIntegration::Instance() {
	return static_cast<WindowsIntegration&>(Integration::Instance());
}

bool WindowsIntegration::nativeEventFilter(
		const QByteArray &eventType,
		void *message,
		native_event_filter_result *result) {
	return Core::Sandbox::Instance().customEnterFromEventLoop([&] {
		const auto msg = static_cast<MSG*>(message);
		return processEvent(
			msg->hwnd,
			msg->message,
			msg->wParam,
			msg->lParam,
			(LRESULT*)result);
	});
}

void WindowsIntegration::createCustomJumpList() {
	_jumpList = base::WinRT::TryCreateInstance<ICustomDestinationList>(
		CLSID_DestinationList);
	if (!_jumpList) {
		return;
	}
	if (Core::Telega::UseMaterial3Style()) {
		rpl::combine(
			Core::Telega::GhostModeValue(),
			Core::Telega::ProtectMainWindowValue()
		) | rpl::on_next([=](bool ghost, bool) {
			_ghostMode = ghost;
			refreshCustomJumpList();
		}, _jumpListLifetime);
	} else {
		refreshCustomJumpList();
	}
}

void WindowsIntegration::refreshCustomJumpList() {
	auto added = false;
	auto maxSlots = UINT();
	auto removed = winrt::com_ptr<IObjectArray>();
	if (FAILED(_jumpList->BeginList(&maxSlots, IID_PPV_ARGS(removed.put())))) {
		return;
	}
	const auto guard = gsl::finally([&] {
		if (added) {
			_jumpList->CommitList();
		} else {
			_jumpList->AbortList();
		}
	});
	const auto collection = base::WinRT::TryCreateInstance<IObjectCollection>(
		CLSID_EnumerableObjectCollection);
	if (!collection) {
		return;
	}
	const auto exe = QDir::toNativeSeparators(cExeDir() + cExeName()).toStdWString();
	const auto dir = QDir::toNativeSeparators(
		QDir(cWorkingDir()).absolutePath()).toStdWString();
	const auto append = [&](const QString &arguments, const QString &title,
			const std::wstring &icon) {
		const auto link = base::WinRT::TryCreateInstance<IShellLink>(CLSID_ShellLink);
		if (!link) {
			return false;
		}
		const auto store = link.try_as<IPropertyStore>();
		if (!store
			|| FAILED(link->SetArguments(arguments.toStdWString().c_str()))
			|| FAILED(link->SetPath(exe.c_str()))
			|| FAILED(link->SetWorkingDirectory(dir.c_str()))
			|| FAILED(link->SetIconLocation(icon.c_str(), 0))) {
			return false;
		}
		const auto set = [&](const PROPERTYKEY &key, const std::wstring &value) {
			auto property = PROPVARIANT();
			if (FAILED(InitPropVariantFromString(value.c_str(), &property))) {
				return false;
			}
			const auto result = store->SetValue(key, property);
			PropVariantClear(&property);
			return SUCCEEDED(result);
		};
		return set(AppUserModelId::Key(), AppUserModelId::Id())
			&& set(PKEY_Title, title.toStdWString())
			&& SUCCEEDED(store->Commit())
			&& SUCCEEDED(collection->AddObject(link.get()));
	};
	const auto material = Core::Telega::UseMaterial3Style();
	const auto workdir = (material && Core::Launcher::Instance().customWorkingDir())
		? u" -workdir \"%1\""_q.arg(QDir(cWorkingDir()).absolutePath())
		: QString();
	const auto ru = material && Lang::GetInstance().id().startsWith(u"ru"_q);
	if (material) {
		const auto command = u"-noupdate"_q + workdir + u" -telega-task "_q;
		const auto streamer = Core::Telega::StreamerModeEnabled();
		const auto streamerTitle = ru
			? (streamer ? u"Выключить режим стримера"_q : u"Включить режим стримера"_q)
			: (streamer ? u"Disable Streamer Mode"_q : u"Enable Streamer Mode"_q);
		const auto ghostTitle = ru
			? (_ghostMode ? u"Выключить режим призрака"_q : u"Включить режим призрака"_q)
			: (_ghostMode ? u"Disable Ghost Mode"_q : u"Enable Ghost Mode"_q);
		if (!append(command + (streamer ? u"streamer-off"_q : u"streamer-on"_q),
				streamerTitle, exe)
			|| !append(command + (_ghostMode ? u"ghost-off"_q : u"ghost-on"_q),
				ghostTitle, exe)) {
			return;
		}
	}
	const auto quitTitle = material
		? (ru ? u"Закрыть Telega Desktop"_q : u"Quit Telega Desktop"_q)
		: tr::lng_quit_from_tray(tr::now);
	added = append(u"-quit"_q + workdir, quitTitle,
			Tray::QuitJumpListIconPath().toStdWString())
		&& SUCCEEDED(_jumpList->AddUserTasks(collection.get()));
}

void WindowsIntegration::setupTaskbarButtons(HWND window) {
	const auto controller = Core::App().activePrimaryWindow();
	if (!controller
		|| reinterpret_cast<HWND>(controller->widget()->winId()) != window) {
		return;
	}
	if (!_taskbarButtons || _taskbarButtons->window() != window) {
		_taskbarButtons = std::make_unique<TaskbarButtons>(
			_taskbarList.get(),
			window);
	}
	_taskbarButtons->buttonsCreated();
	const auto widget = controller->widget();
	InvokeQueued(widget, [=] { widget->updateWindowIcon(); });
}

bool WindowsIntegration::processEvent(
		HWND hWnd,
		UINT msg,
		WPARAM wParam,
		LPARAM lParam,
		LRESULT *result) {
	if (msg && msg == _taskbarCreatedMsgId) {
		if (!_taskbarList) {
			_taskbarList = base::WinRT::TryCreateInstance<ITaskbarList3>(
				CLSID_TaskbarList,
				CLSCTX_ALL);
			if (_taskbarList) {
				createCustomJumpList();
			}
		}
		if (_taskbarList) {
			setupTaskbarButtons(hWnd);
		}
	}

	// WHY: no WM_ENDSESSION case on purpose. Quitting from this filter destroys
	// the windows while QWindowsContext::windowsProc still uses their
	// QWindowsWindow; Qt's session manager emits aboutToQuit after that use.
	switch (msg) {
	case WM_COMMAND:
		if (HIWORD(wParam) == THBN_CLICKED && _taskbarButtons) {
			_taskbarButtons->buttonClicked(LOWORD(wParam));
		}
		break;

	case WM_TIMECHANGE:
		Core::App().checkAutoLockIn(100);
		break;

	case WM_WTSSESSION_CHANGE:
		if (wParam == WTS_SESSION_LOGOFF
			|| wParam == WTS_SESSION_LOCK) {
			Core::App().setScreenIsLocked(true);
		} else if (wParam == WTS_SESSION_LOGON
			|| wParam == WTS_SESSION_UNLOCK) {
			Core::App().setScreenIsLocked(false);
		}
		break;

	case WM_POWERBROADCAST:
		if (wParam == PBT_APMSUSPEND) {
			if (_powerState != PowerState::SuspendNotified) {
				Core::App().notifySystemSleep();
			}
			_powerState = PowerState::SuspendNotified;
			_powerBroadcastTimer.callOnce(kPowerBroadcastDebounce);
		} else if (wParam == PBT_APMRESUMEAUTOMATIC) {
			if (_powerState == PowerState::Awake
				|| _powerState == PowerState::AutomaticResumeSettled
				|| _powerState == PowerState::UserResumeNotified) {
				Core::App().notifySystemSleep();
			}
			_powerState = PowerState::AutomaticResumeNotified;
			_powerBroadcastTimer.callOnce(kPowerBroadcastDebounce);
		} else if (wParam == PBT_APMRESUMESUSPEND) {
			if (_powerState == PowerState::Awake) {
				Core::App().notifySystemSleep();
			}
			_powerState = PowerState::UserResumeNotified;
			_powerBroadcastTimer.callOnce(kPowerBroadcastDebounce);
		}
		break;

	case WM_SETTINGCHANGE:
		RefreshTaskbarThemeValue();
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
		Core::App().settings().setSystemDarkMode(Platform::IsDarkMode());
#endif // Qt < 6.5.0
		Core::App().tray().updateIconCounters();
		if (_taskbarButtons) {
			_taskbarButtons->refreshTheme();
		}
		if (_jumpList) {
			refreshCustomJumpList();
		}
		break;
	}
	return false;
}

std::unique_ptr<Integration> CreateIntegration() {
	return std::make_unique<WindowsIntegration>();
}

} // namespace Platform
