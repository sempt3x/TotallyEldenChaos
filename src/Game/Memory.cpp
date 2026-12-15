#include "Game/Memory.h"

#include <Windows.h>

namespace Chaos::Mem
{
	namespace
	{
		// The __try blocks live in functions without C++ objects that need unwinding (MSVC requirement).
		bool CopyGuarded(void* a_destination, const void* a_source, std::size_t a_size) noexcept
		{
			__try {
				std::memcpy(a_destination, a_source, a_size);
				return true;
			} __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION || GetExceptionCode() == EXCEPTION_GUARD_PAGE ||
			            GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR ?
			                EXCEPTION_EXECUTE_HANDLER :
			                EXCEPTION_CONTINUE_SEARCH) {
				return false;
			}
		}
	}

	bool ReadRaw(std::uintptr_t a_address, void* a_out, std::size_t a_size) noexcept
	{
		if (!IsValidPointer(a_address) || a_size == 0) {
			return false;
		}
		return CopyGuarded(a_out, reinterpret_cast<const void*>(a_address), a_size);
	}

	bool WriteRaw(std::uintptr_t a_address, const void* a_in, std::size_t a_size) noexcept
	{
		if (!IsValidPointer(a_address) || a_size == 0) {
			return false;
		}
		return CopyGuarded(reinterpret_cast<void*>(a_address), a_in, a_size);
	}

	bool WriteProtected(std::uintptr_t a_address, const void* a_in, std::size_t a_size) noexcept
	{
		if (!IsValidPointer(a_address) || a_size == 0) {
			return false;
		}
		DWORD old = 0;
		if (!::VirtualProtect(reinterpret_cast<void*>(a_address), a_size, PAGE_EXECUTE_READWRITE, &old)) {
			return false;
		}
		const bool ok = CopyGuarded(reinterpret_cast<void*>(a_address), a_in, a_size);
		DWORD ignored = 0;
		::VirtualProtect(reinterpret_cast<void*>(a_address), a_size, old, &ignored);
		::FlushInstructionCache(::GetCurrentProcess(), reinterpret_cast<void*>(a_address), a_size);
		return ok;
	}

	const Module& GameModule()
	{
		static const Module module = [] {
			Module result;
			const auto base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
			if (!base) {
				return result;
			}
			const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
			const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
			result.base = base;
			result.size = nt->OptionalHeader.SizeOfImage;

			const auto* section = IMAGE_FIRST_SECTION(nt);
			for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
				const std::string_view name(reinterpret_cast<const char*>(section->Name), strnlen(reinterpret_cast<const char*>(section->Name), 8));
				if (name == ".text" && section->Misc.VirtualSize > 0) {
					result.textStart = base + section->VirtualAddress;
					result.textSize = std::min<std::size_t>(section->Misc.VirtualSize, result.size - section->VirtualAddress);
					break;
				}
			}
			if (!result.textStart) {
				result.textStart = base;
				result.textSize = result.size;
			}
			return result;
		}();
		return module;
	}

	std::string GameVersion()
	{
		std::wstring path(MAX_PATH, L'\0');
		const DWORD length = ::GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
		if (length == 0 || length >= path.size()) {
			return {};
		}
		path.resize(length);

		DWORD      handle = 0;
		const auto size = ::GetFileVersionInfoSizeW(path.c_str(), &handle);
		if (size == 0) {
			return {};
		}
		std::vector<std::byte> data(size);
		if (!::GetFileVersionInfoW(path.c_str(), 0, size, data.data())) {
			return {};
		}
		VS_FIXEDFILEINFO* info = nullptr;
		UINT              infoSize = 0;
		if (!::VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &infoSize) || !info) {
			return {};
		}
		return std::format("{}.{}.{}.{}", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
			HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
	}
}
