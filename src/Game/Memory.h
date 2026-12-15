#pragma once

namespace Chaos::Mem
{
	// The mod runs inside eldenring.exe: game memory is read and written directly. Every access goes through
	// these functions, which catch access violations (a pointer chain that broke during a loading screen,
	// a freed object). A failed access returns false / nullopt instead of crashing the game.

	inline constexpr std::uintptr_t kMinPointer = 0x10000;
	inline constexpr std::uintptr_t kMaxPointer = 0x7FFF'FFFF'FFFF;

	[[nodiscard]] constexpr bool IsValidPointer(std::uintptr_t a_value) noexcept
	{
		return a_value >= kMinPointer && a_value <= kMaxPointer;
	}

	bool ReadRaw(std::uintptr_t a_address, void* a_out, std::size_t a_size) noexcept;
	bool WriteRaw(std::uintptr_t a_address, const void* a_in, std::size_t a_size) noexcept;

	// Writes into code or read-only data: makes the pages writable for the moment and flushes the
	// instruction cache afterwards.
	bool WriteProtected(std::uintptr_t a_address, const void* a_in, std::size_t a_size) noexcept;

	template <class T>
	[[nodiscard]] std::optional<T> Read(std::uintptr_t a_address) noexcept
	{
		static_assert(std::is_trivially_copyable_v<T>);
		T value{};
		if (!IsValidPointer(a_address) || !ReadRaw(a_address, &value, sizeof(T))) {
			return std::nullopt;
		}
		return value;
	}

	template <class T>
	bool Write(std::uintptr_t a_address, const T& a_value) noexcept
	{
		static_assert(std::is_trivially_copyable_v<T>);
		return IsValidPointer(a_address) && WriteRaw(a_address, &a_value, sizeof(T));
	}

	// reads a pointer and checks that it looks like one
	[[nodiscard]] inline std::optional<std::uintptr_t> ReadPointer(std::uintptr_t a_address) noexcept
	{
		const auto value = Read<std::uintptr_t>(a_address);
		if (!value || !IsValidPointer(*value)) {
			return std::nullopt;
		}
		return value;
	}

	struct Module
	{
		std::uintptr_t base{ 0 };
		std::size_t    size{ 0 };
		std::uintptr_t textStart{ 0 };  // .text section (the code the patterns are searched in)
		std::size_t    textSize{ 0 };
	};

	// eldenring.exe (the process's main module)
	[[nodiscard]] const Module& GameModule();

	// File version of eldenring.exe, e.g. "2.7.2.0" (empty if it cannot be read)
	[[nodiscard]] std::string GameVersion();
}
