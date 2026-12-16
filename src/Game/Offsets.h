#pragma once

namespace Chaos::Offsets
{
	// Everything the mod knows about the game's memory comes from offsets.json (next to the DLL):
	// byte patterns that find static pointers and functions in eldenring.exe, pointer chains in Cheat Engine
	// notation ("[[[WorldChrMan]+10EF8]+0]+138"), code patches and param patches. A game update usually only
	// needs a new offsets.json; anything that cannot be found switches off the effects that need it.

	enum class ResolveKind : std::uint8_t
	{
		kRipRelative,  // mov rax,[rip+disp32]: address of the static variable
		kCallRel32,    // call disp32: the called function
		kJmpRel32,     // jmp / jcc disp32: the jump target
		kDirect,       // the match itself (+ offsetPosition): a function start or the byte to patch
	};

	struct PatternDef
	{
		std::string name;
		std::string pattern;
		int         offsetPosition{ 0 };
		int         instructionOffset{ 0 };
		int         instructionLength{ 0 };
		int         additionalOffset{ 0 };
		ResolveKind resolve{ ResolveKind::kRipRelative };
		bool        optional{ false };  // only for extras: not counted as missing, and must match exactly once
		std::string description;
	};

	struct PointerDef
	{
		std::string               name;
		std::string               base;  // pattern name
		std::int64_t              baseOffset{ 0 };
		std::vector<std::int64_t> offsets;  // a dereference before each one
		std::string               error;    // parse error: pointer unusable
	};

	struct PatchDef
	{
		std::string               name;
		std::string               base;      // pattern name (Direct)
		std::vector<std::int16_t> original;  // -1 = any byte
		std::vector<std::uint8_t> patch;
		std::string               description;
	};

	enum class FieldType : std::uint8_t
	{
		kByte,
		kInt16,
		kUInt16,
		kInt32,
		kUInt32,
		kFloat,
		kBit,
	};

	struct ParamField
	{
		std::string   name;
		std::uint32_t offset{ 0 };
		FieldType     type{ FieldType::kInt32 };
		int           bit{ 0 };
		double        value{ 0.0 };
	};

	struct ParamPatchDef
	{
		std::string              name;
		std::string              base;   // CSRegulationManager
		std::string              param;  // e.g. "BuddyStoneParam"
		std::vector<std::int32_t> rows;  // empty = every row
		std::vector<ParamField>  fields;
		std::string              description;
	};

	// Loads offsets.json; on error the mod runs without game access (every effect unavailable).
	bool Load(std::string& a_error);

	// Searches every pattern in eldenring.exe. Returns how many were found. Can be called again (e.g. after
	// waiting for the game to finish unpacking its code): only patterns not found yet are searched again.
	int  ResolvePatterns();
	[[nodiscard]] int PatternCount();
	[[nodiscard]] int ResolvedCount();
	[[nodiscard]] std::vector<std::string> MissingPatterns();

	[[nodiscard]] const std::vector<std::string>& TestedGameVersions();
	[[nodiscard]] const std::string&              PlayerValidityPointer();

	[[nodiscard]] std::optional<std::uintptr_t> Pattern(std::string_view a_name);
	[[nodiscard]] bool                          HasPattern(std::string_view a_name);

	// Address the pointer chain ends at, right now (nullopt while the chain is broken, e.g. on a loading screen)
	[[nodiscard]] std::optional<std::uintptr_t> Pointer(std::string_view a_name);
	// The chain is defined and its base pattern was found (it may still fail to resolve at the moment)
	[[nodiscard]] bool                          HasPointer(std::string_view a_name);

	[[nodiscard]] const PatchDef*      Patch(std::string_view a_name);
	[[nodiscard]] const ParamPatchDef* ParamPatch(std::string_view a_name);

	template <class T>
	[[nodiscard]] std::optional<T> Get(std::string_view a_pointer);

	template <class T>
	bool Set(std::string_view a_pointer, const T& a_value);
}

#include "Game/Memory.h"

namespace Chaos::Offsets
{
	template <class T>
	std::optional<T> Get(std::string_view a_pointer)
	{
		const auto address = Pointer(a_pointer);
		return address ? Mem::Read<T>(*address) : std::nullopt;
	}

	template <class T>
	bool Set(std::string_view a_pointer, const T& a_value)
	{
		const auto address = Pointer(a_pointer);
		return address && Mem::Write<T>(*address, a_value);
	}
}
