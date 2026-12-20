#include "CrashLog.h"
#include "Log.h"
#include "Paths.h"

#include <Windows.h>
#include <fstream>
#include <stdexcept>
#include <thread>

namespace Chaos
{
	namespace fs = std::filesystem;
	namespace
	{
		void Check(bool condition, const char* message)
		{
			if (!condition) {
				throw std::runtime_error(message);
			}
		}

		std::string Read(const fs::path& path)
		{
			std::ifstream file(path);
			return { std::istreambuf_iterator<char>(file), {} };
		}

		int forwarded = 0;
		LONG WINAPI OtherHandler(EXCEPTION_POINTERS*)
		{
			++forwarded;
			return EXCEPTION_CONTINUE_SEARCH;
		}
	}

	void TestCrashLog()
	{
		const auto& dir = Paths::ModDir();
		const auto path = dir / "TotallyEldenChaos-crash.log";
		std::ofstream(path) << "previous report";

		// Each simulated restart must close the file, including the logger registry's reference.
		const auto original = spdlog::default_logger();
		const auto closeSession = [&] {
			spdlog::set_default_logger(original);
			spdlog::drop("TotallyEldenChaos");
		};
		const auto logPath = Paths::LogFile();
		std::ofstream(logPath) << "previous session\n";
		const auto viewer = ::CreateFileW(logPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
			nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		Check(viewer != INVALID_HANDLE_VALUE, "Cannot open the log for viewing");
		Log::Init();
		logger::info("new session");
		closeSession();
		::CloseHandle(viewer);
		const auto combined = Read(logPath);
		Check(combined.contains("previous session") && combined.contains("new session"), "Open log truncated or disabled");

		for (int session = 1; session <= 7; ++session) {
			Log::Init();
			logger::info("session #{}", session);
			closeSession();
		}
		Log::Init();
		for (int i = 1; i <= 5; ++i) {
			const auto old = Read(dir / std::format("TotallyEldenChaos.{}.log", i));
			Check(old.contains(std::format("[thread {}] [info] session #{}", ::GetCurrentThreadId(), 8 - i)), "Session rotation");
		}
		Check(!fs::exists(dir / "TotallyEldenChaos.6.log"), "Too many old sessions");
		CrashLog::Install(dir, "test build");
		::SetUnhandledExceptionFilter(OtherHandler);
		CrashLog::Install();
		const auto filter = ::SetUnhandledExceptionFilter(nullptr);
		Check(filter && filter != OtherHandler, "Filter not reinstalled");
		Check(Read(path) == "previous report", "Startup overwrote crash report");

		for (int i = 0; i < 17; ++i) {
			CrashLog::Event("event #" + std::to_string(i) + ".");
		}
		CONTEXT context{};
		::RtlCaptureContext(&context);
		EXCEPTION_RECORD record{};
		record.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
		record.ExceptionAddress = reinterpret_cast<void*>(context.Rip);
		record.NumberParameters = 2;
		record.ExceptionInformation[0] = 1;
		record.ExceptionInformation[1] = 0x1234;
		EXCEPTION_POINTERS info{ &record, &context };
		{
			CrashLog::Scope outer("Game update");
			{
				CrashLog::Scope inner("Start", "runes.gift");
				Check(CrashLog::CurrentEffect() == "runes.gift", "Missing effect ID");
				Check(filter(&info) == EXCEPTION_CONTINUE_SEARCH && forwarded == 1, "Other handler skipped");
			}
			Check(CrashLog::CurrentEffect().empty(), "Leaked effect ID");
		}
		const auto report = Read(path);
		Check(!report.contains("previous report") && report.contains("test build"), "Report replacement");
		Check(report.contains("EXCEPTION_ACCESS_VIOLATION") && report.contains("writing address 0x1234"), "Exception detail");
		Check(report.contains("Start runes.gift") && report.contains("ChaosTests.exe+") && report.contains("Call stack:"), "Crash context");
		Check(!report.contains("event #0.") && report.find("event #1.") < report.find("event #16.") &&
			report.contains("event #16."), "Bounded history in chronological order");
		const auto sessionLog = Read(Paths::LogFile());
		Check(sessionLog.contains("event #0.") && sessionLog.contains("writing address 0x1234"), "Session log");

		// A crash on a different thread should include the history but never another thread's step.
		CrashLog::Scope mainStep("Tick", "player.god_mode");
		std::thread worker([&] {
			::RtlCaptureContext(&context);
			record.ExceptionAddress = reinterpret_cast<void*>(context.Rip);
			record.NumberParameters = 0;
			filter(&info);
		});
		worker.join();
		const auto second = Read(path);
		Check(forwarded == 2 && second.contains("event #16.") && !second.contains("player.god_mode") &&
			!second.contains("runes.gift") && !second.contains("writing address"), "Cross-thread context");
		closeSession();
	}
}
