#pragma once

#include "Game/Offsets.h"

namespace Chaos
{
	enum class Category : std::uint8_t
	{
		kPlayer,
		kMovement,
		kStamina,
		kRunes,
		kEnemies,
		kStats,
		kCamera,
		kWorld,
		kItems,
		kMisc,
	};

	// How long an effect runs. Normal and short follow [General] fTimedDuration / fShortDuration, like in
	// Totally Skyrim Chaos: longer than the time between two effects, so several run at the same time.
	enum class Length : std::uint8_t
	{
		kFixed,   // EffectInfo::seconds (0 = instant)
		kShort,   // Config::shortDuration
		kNormal,  // Config::timedDuration
	};

	struct EffectInfo
	{
		std::string_view              id;      // stable key, used in the INI (e.g. "player.god_mode")
		std::string_view              name;    // German, shown in the HUD and chat (UTF-8)
		std::string_view              nameEn;  // English
		std::string_view              description;
		std::string_view              descriptionEn;
		Category                      category{ Category::kMisc };
		Length                        length{ Length::kFixed };
		float                         seconds{ 0.0f };    // Length::kFixed only, 0 = instant
		float                         cooldown{ 60.0f };  // seconds before it can run again
		std::vector<std::string_view> groups{};          // effects that share a group never run at the same time
		std::vector<std::string_view> pointers{};        // offsets.json pointers it needs
		std::vector<std::string_view> patterns{};        // offsets.json patterns it needs
		bool                          enabledByDefault{ true };
		int                           defaultWeight{ 10 };
	};

	class Effect
	{
	public:
		explicit Effect(EffectInfo a_info) :
			_info(std::move(a_info))
		{}
		virtual ~Effect() = default;

		Effect(const Effect&) = delete;
		Effect& operator=(const Effect&) = delete;

		[[nodiscard]] const EffectInfo& Info() const noexcept { return _info; }
		[[nodiscard]] std::string_view  Name() const;  // in the language picked by sLanguage
		[[nodiscard]] std::string_view  Description() const;
		[[nodiscard]] bool              IsTimed() const noexcept { return _info.length != Length::kFixed || _info.seconds > 0.0f; }
		[[nodiscard]] bool              SharesGroup(const Effect& a_other) const;

		// everything it needs from offsets.json was found in this game version
		[[nodiscard]] virtual bool IsAvailable() const;
		[[nodiscard]] std::string  MissingRequirements() const;

		// filled in from the INI by the controller
		int   weight{ 0 };
		float duration{ 0.0f };
		float cooldown{ 0.0f };

		// All callbacks run on the mod's controller thread, only while the player character is loaded.
		[[nodiscard]] virtual bool CanStart() { return true; }
		virtual void               Start() = 0;
		virtual void               Tick([[maybe_unused]] float a_delta) {}
		virtual void               Stop() {}

	protected:
		template <class T>
		std::optional<T> Get(std::string_view a_pointer)
		{
			auto value = Offsets::Get<T>(a_pointer);
			if (!value) {
				WarnAccess("read", a_pointer);
			}
			return value;
		}

		template <class T>
		bool Set(std::string_view a_pointer, const T& a_value)
		{
			if (!Offsets::Set<T>(a_pointer, a_value)) {
				WarnAccess("write", a_pointer);
				return false;
			}
			return true;
		}

		// Writes the player's HP. Effects that react to hits and heals (HpWatchEffect) ignore changes made this
		// way: with several effects at once, "half health" must not count as a hit for "double pain".
		bool                              SetOwnHp(std::int32_t a_hp);
		[[nodiscard]] static std::int64_t OwnHpChanges() noexcept { return _ownHpChanges; }

		// sets or clears a_mask in a byte flag; returns the bits of a_mask that were set before
		std::optional<std::uint8_t> SetFlagBits(std::string_view a_pointer, std::uint8_t a_mask, bool a_on);

		void Warn(std::string_view a_message);  // at most every 5 s per effect
		void Log(std::string_view a_message);   // "Effect 'id': message"

	private:
		void WarnAccess(std::string_view a_action, std::string_view a_pointer);

		EffectInfo                            _info;
		std::chrono::steady_clock::time_point _lastWarning{};
		static inline std::int64_t            _ownHpChanges{ 0 };  // sum of all SetOwnHp changes (controller thread only)
	};

	using EffectList = std::vector<std::unique_ptr<Effect>>;

	// milliseconds on a steady clock (for effects that act every n seconds)
	[[nodiscard]] std::int64_t NowMs();

	// Effects/*.cpp
	void AddPlayerEffects(EffectList& a_list);
	void AddMovementEffects(EffectList& a_list);
	void AddItemEffects(EffectList& a_list);
	void AddRuneEffects(EffectList& a_list);
	// Retry a deferred escrow payout when its character is loaded, even while chaos is paused.
	void RefundPendingRunes();
	void AddEnemyEffects(EffectList& a_list);
	void AddStatEffects(EffectList& a_list);
	void AddWorldEffects(EffectList& a_list);

	inline EffectList CreateAllEffects()
	{
		EffectList list;
		AddPlayerEffects(list);
		AddMovementEffects(list);
		AddItemEffects(list);
		AddRuneEffects(list);
		AddEnemyEffects(list);
		AddStatEffects(list);
		AddWorldEffects(list);
		return list;
	}

	// pointer names from offsets.json
	namespace Ptr
	{
		inline constexpr auto kHp = "PlayerHp"sv;
		inline constexpr auto kMaxHp = "PlayerMaxHp"sv;
		inline constexpr auto kFp = "PlayerFp"sv;
		inline constexpr auto kMaxFp = "PlayerMaxFp"sv;
		inline constexpr auto kStamina = "PlayerStamina"sv;
		inline constexpr auto kMaxStamina = "PlayerMaxStamina"sv;
		inline constexpr auto kPosX = "PlayerPosX"sv;
		inline constexpr auto kPosY = "PlayerPosY"sv;
		inline constexpr auto kPosZ = "PlayerPosZ"sv;
		inline constexpr auto kRunes = "PlayerRunes"sv;
		inline constexpr auto kSaveSlot = "PlayerSaveSlot"sv;
		inline constexpr auto kSoulLevel = "PlayerSoulLevel"sv;
		inline constexpr auto kChrFlags = "PlayerChrFlags"sv;
		inline constexpr auto kChrFlags2 = "PlayerChrFlags2"sv;
		inline constexpr auto kChrFlags3 = "PlayerChrFlags3"sv;
		inline constexpr auto kDataFlags = "PlayerDataFlags"sv;
		inline constexpr auto kAnimSpeed = "PlayerAnimSpeed"sv;
		inline constexpr auto kControlsDisabled = "ControlsDisabled"sv;
		inline constexpr std::array<std::string_view, 8> kAttributes{ "PlayerVigor"sv, "PlayerMind"sv, "PlayerEndurance"sv,
			"PlayerStrength"sv, "PlayerDexterity"sv, "PlayerIntelligence"sv, "PlayerFaith"sv, "PlayerArcane"sv };
	}

	inline constexpr std::uint32_t kMaxRunes = 999'999'999;

	[[nodiscard]] inline std::uint32_t ClampRunes(double a_value)
	{
		return static_cast<std::uint32_t>(std::clamp(std::round(a_value), 0.0, static_cast<double>(kMaxRunes)));
	}
}
