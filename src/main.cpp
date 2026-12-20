#include "Config.h"
#include "Controller.h"
#include "CrashLog.h"
#include "Game/Memory.h"
#include "Game/Offsets.h"
#include "Game/SaveBackup.h"
#include "Game/Teleports.h"
#include "Lang.h"
#include "Log.h"
#include "Overlay.h"
#include "Paths.h"

#include <Windows.h>

// TotallyEldenChaos.dll is loaded into eldenring.exe by ModEngine 2 (external_dlls in config_eldenring.toml)
// or any other DLL loader. Everything happens on a thread of its own: DllMain must stay short.

namespace
{
	using namespace Chaos;

	struct WindowSearch
	{
		DWORD pid;
		HWND  found;
	};

	BOOL CALLBACK FindGameWindow(HWND a_hwnd, LPARAM a_param)
	{
		auto* search = reinterpret_cast<WindowSearch*>(a_param);
		DWORD pid = 0;
		::GetWindowThreadProcessId(a_hwnd, &pid);
		if (pid == search->pid && ::IsWindowVisible(a_hwnd) && !::GetWindow(a_hwnd, GW_OWNER)) {
			wchar_t className[64]{};
			::GetClassNameW(a_hwnd, className, 64);
			if (std::wstring_view(className) != L"TotallyEldenChaosDummy") {
				search->found = a_hwnd;
				return FALSE;
			}
		}
		return TRUE;
	}

	HWND WaitForGameWindow(std::chrono::seconds a_timeout)
	{
		const auto deadline = std::chrono::steady_clock::now() + a_timeout;
		while (std::chrono::steady_clock::now() < deadline) {
			WindowSearch search{ ::GetCurrentProcessId(), nullptr };
			::EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&search));
			if (search.found) {
				return search.found;
			}
			std::this_thread::sleep_for(250ms);
		}
		return nullptr;
	}

	DWORD WINAPI InitThread(LPVOID)
	{
		::SetThreadDescription(::GetCurrentThread(), L"TotallyEldenChaos init");
		Log::Init();
		const auto gameVersion = Mem::GameVersion();
		const auto versions = std::format("TotallyEldenChaos {}, eldenring.exe {}", TEC_VERSION,
			gameVersion.empty() ? "(version unknown)" : gameVersion);
		logger::info("Loading {} - {}", versions, Paths::ToUtf8(Paths::ModDir()));
		CrashLog::Install(Paths::ModDir(), versions);
		const CrashLog::Scope init("Initialization");
		CrashLog::Event("Loading settings");

		auto& config = Config::Get();
		config.Load();

		// before the game reads the save (title screen)
		if (config.backupSave) {
			const CrashLog::Scope backup("Save backup");
			const int copied = SaveBackup::Run(config.backupsToKeep);
			logger::info("Save backup: {} file(s) copied", copied);
		}

		CrashLog::Event("Loading offsets and teleports");

		std::string offsetsError;
		const bool  offsetsLoaded = Offsets::Load(offsetsError);
		if (!offsetsLoaded) {
			logger::error("offsets.json: {}", offsetsError);
		}
		Teleports::Load();

		// the HUD needs the game's window and swap chain
		if (const auto window = WaitForGameWindow(120s)) {
			CrashLog::Install();  // the game may have installed its own handler during startup
			const CrashLog::Scope overlay("Installing HUD");
			Controller::Get().SetGameWindow(window);
			Overlay::Install();
		} else {
			logger::error("The game window did not appear within 2 minutes - running without HUD");
		}

		if (!offsetsLoaded) {
			Controller::Get().Toast("Totally Elden Chaos", std::string(Tr("offsets.json fehlt oder ist fehlerhaft – siehe TotallyEldenChaos.log",
				"offsets.json is missing or invalid – see TotallyEldenChaos.log")), true);
		} else {
			// Parts of the game's code are decrypted while it starts: search again for what is missing.
			int resolved = 0;
			for (int attempt = 0; attempt < 8; ++attempt) {
				resolved = Offsets::ResolvePatterns();
				if (resolved == Offsets::PatternCount()) {
					break;
				}
				std::this_thread::sleep_for(5s);
			}
			CrashLog::Event(std::format("Resolved {} of {} patterns", resolved, Offsets::PatternCount()));
			for (const auto& missing : Offsets::MissingPatterns()) {
				logger::warn("Pattern not found: {} - effects that need it are switched off", missing);
			}

			const auto& tested = Offsets::TestedGameVersions();
			const bool  versionTested = gameVersion.empty() || tested.empty() || std::ranges::find(tested, gameVersion) != tested.end();
			if (!versionTested) {
				logger::warn("Game version {} is not listed in offsets.json (tested: {})", gameVersion, tested.front());
			}

			if (resolved < Offsets::PatternCount()) {
				Controller::Get().Toast("Totally Elden Chaos",
					TrFormat("{} von {} Speicheradressen gefunden – einige Effekte sind aus", "{} of {} memory addresses found – some effects are off",
						resolved, Offsets::PatternCount()),
					true);
			} else if (!versionTested) {
				Controller::Get().Toast("Totally Elden Chaos",
					TrFormat("Spielversion {} wurde nicht getestet", "Game version {} was not tested", gameVersion), true);
			}
		}

		Controller::Get().Init();
		Controller::Get().Start();
		CrashLog::Event("Started");
		return 0;
	}
}

BOOL APIENTRY DllMain(HMODULE a_module, DWORD a_reason, LPVOID)
{
	if (a_reason == DLL_PROCESS_ATTACH) {
		::DisableThreadLibraryCalls(a_module);
		if (const auto thread = ::CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr)) {
			::CloseHandle(thread);
		}
	}
	return TRUE;
}
