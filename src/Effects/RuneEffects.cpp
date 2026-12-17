#include "Effects/Common.h"
#include "Game/GameFunctions.h"

namespace Chaos
{
	namespace
	{
		using namespace Effects;

		const std::vector<std::string_view> kRunePointers{ Ptr::kRunes };
		const std::vector<std::string_view> kRuneFlowGroup{ "rune_flow" };

		// Controller thread only. A loading screen can change the character and the
		// addresses of player data. Never retain a pointer across frames.
		std::map<int, std::uint32_t> pendingRefunds;

		std::optional<int> CurrentSlot()
		{
			const auto slot = Offsets::Get<std::int32_t>(Ptr::kSaveSlot);
			return slot && *slot >= 0 && *slot < 10 ? slot : std::nullopt;
		}

		bool WriteRunes(int a_slot, std::uintptr_t a_address, std::uint32_t a_amount)
		{
			return Game::PlayerLoaded() && CurrentSlot() == a_slot && Offsets::Pointer(Ptr::kRunes) == a_address &&
			       Mem::Write(a_address, a_amount);
		}

		// one change of the held runes
		class RuneChange final : public Effect
		{
		public:
			using Change = std::function<std::uint32_t(std::uint32_t)>;

			RuneChange(EffectInfo a_info, Change a_change) :
				Effect(std::move(a_info)), _change(std::move(a_change))
			{}

			void Start() override
			{
				if (const auto runes = Get<std::uint32_t>(Ptr::kRunes)) {
					Set<std::uint32_t>(Ptr::kRunes, std::min(kMaxRunes, _change(*runes)));
				}
			}

		private:
			Change _change;
		};

		// a share of the runes per second
		class RuneFlow final : public Effect
		{
		public:
			RuneFlow(EffectInfo a_info, double a_percentPerSecond) :
				Effect(std::move(a_info)), _percent(a_percentPerSecond)
			{}

			void Start() override { _next = NowMs() + 1000; }
			void Tick(float) override
			{
				if (NowMs() < _next) {
					return;
				}
				_next += 1000;
				const auto runes = Get<std::uint32_t>(Ptr::kRunes);
				if (runes && *runes > 0) {
					const double delta = std::max(1.0, std::abs(*runes * _percent / 100.0));
					Set<std::uint32_t>(Ptr::kRunes, ClampRunes(*runes + (_percent < 0 ? -delta : delta)));
				}
			}

		private:
			double       _percent;
			std::int64_t _next{ 0 };
		};

		class RuneEscrow final : public Effect
		{
		public:
			RuneEscrow() :
				Effect({ .id = "runes.escrow",
					.name = "Runen auf Treuhand",
					.nameEn = "Runes in Escrow",
					.description = "Deine Runen verschwinden für 60 s – stirbst du, sind sie weg.",
					.descriptionEn = "Your runes vanish for 60 s – lost if you die.",
					.category = Category::kRunes,
					.seconds = 60.0f,
					.cooldown = 180.0f,
					.groups = kRuneFlowGroup,
					.pointers = { Ptr::kRunes, Ptr::kHp, Ptr::kSaveSlot } })
			{}

			bool CanStart() override
			{
				const auto slot = CurrentSlot();
				return slot && !pendingRefunds.contains(*slot) && Offsets::Get<std::int32_t>(Ptr::kHp).value_or(0) > 0;
			}

			void Start() override
			{
				_held = 0;
				const auto slot = CurrentSlot();
				const auto address = Offsets::Pointer(Ptr::kRunes);
				const auto runes = address ? Mem::Read<std::uint32_t>(*address) : std::nullopt;
				if (!slot || pendingRefunds.contains(*slot) || !runes || *runes > kMaxRunes ||
				    !WriteRunes(*slot, *address, 0)) {
					throw std::runtime_error("could not safely hold runes");
				}
				_owner = *slot;
				_held = *runes;
			}

			void Tick(float) override
			{
				if (_held && CurrentSlot() == _owner && Get<std::int32_t>(Ptr::kHp).value_or(1) <= 0) {
					Log(std::format("died - {} runes are lost", _held));
					_held = 0;
				}
			}

			void Stop() override
			{
				if (Game::PlayerLoaded()) {
					Tick(0.0f);  // death on the final tick or right before a reset
				}
				if (_held) {
					pendingRefunds[_owner] = _held;
					_held = 0;
					RefundPendingRunes();
					if (pendingRefunds.contains(_owner)) {
						Log(std::format("refund deferred for save slot {}", _owner));
					}
				}
			}

		private:
			std::uint32_t _held{ 0 };
			int           _owner{ -1 };
		};

		class RuneTax final : public HpWatchEffect
		{
		public:
			RuneTax() :
				HpWatchEffect({ .id = "runes.tax",
					.name = "Runensteuer",
					.nameEn = "Rune Tax",
					.description = "Jeder Treffer kostet 10 % deiner Runen.",
					.descriptionEn = "Every hit you take costs 10% of your runes.",
					.category = Category::kRunes,
					.length = Length::kNormal,
					.groups = { "damage_runes" },
					.pointers = { Ptr::kHp, Ptr::kMaxHp, Ptr::kRunes } })
			{}

		protected:
			void OnDamage(int, int) override
			{
				if (const auto runes = Get<std::uint32_t>(Ptr::kRunes); runes && *runes > 0) {
					Set<std::uint32_t>(Ptr::kRunes, *runes - *runes / 10);
				}
			}
		};

		class WheelOfFortune final : public Effect
		{
		public:
			WheelOfFortune() :
				Effect({ .id = "runes.wheel_of_fortune",
					.name = "Glücksrad",
					.nameEn = "Wheel of Fortune",
					.description = "Runen ×2/×3/×5, +1000/5000/20000, 0 Runen, +1 Level – oder Tod.",
					.descriptionEn = "Runes x2/x3/x5, +1000/5000/20000, 0 runes, +1 level – or death.",
					.category = Category::kRunes,
					.cooldown = 180.0f,
					.groups = { "hp" },  // one of the fields is death
					.pointers = { Ptr::kRunes, Ptr::kHp } })
			{}

			void Start() override
			{
				const auto runes = Get<std::uint32_t>(Ptr::kRunes);
				if (!runes) {
					return;
				}
				const double r = *runes;
				std::string  result;
				switch (Rng::Int(0, 10)) {
				case 0:
				case 1:
					result = SetRunes(ClampRunes(r * 2.0), "x2");
					break;
				case 2:
					result = SetRunes(ClampRunes(r * 3.0), "x3");
					break;
				case 3:
					result = SetRunes(ClampRunes(r * 5.0), "x5");
					break;
				case 4:
				case 5:
					result = SetRunes(ClampRunes(r + 1000.0), "+1000 runes");
					break;
				case 6:
					result = SetRunes(ClampRunes(r + 5000.0), "+5000 runes");
					break;
				case 7:
					result = SetRunes(ClampRunes(r + 20000.0), "+20000 runes");
					break;
				case 8:
					result = SetRunes(0, "0 runes");
					break;
				case 9:
					{
						const auto stat = Stats::LevelUp();
						result = stat ? std::format("+1 level ({})", *stat) : "+1 level (failed)";
						break;
					}
				default:
					result = SetOwnHp(0) ? "death" : "death (failed)";
					break;
				}
				Log(result);
			}

		private:
			std::string SetRunes(std::uint32_t a_runes, std::string_view a_text)
			{
				Set<std::uint32_t>(Ptr::kRunes, a_runes);
				return std::string(a_text);
			}
		};
	}

	void RefundPendingRunes()
	{
		if (pendingRefunds.empty() || !Game::PlayerLoaded()) {
			return;
		}
		const auto slot = CurrentSlot();
		const auto it = slot ? pendingRefunds.find(*slot) : pendingRefunds.end();
		if (it == pendingRefunds.end() || Offsets::Get<std::int32_t>(Ptr::kHp).value_or(0) <= 0) {
			return;
		}
		const auto address = Offsets::Pointer(Ptr::kRunes);
		const auto now = address ? Mem::Read<std::uint32_t>(*address) : std::nullopt;
		if (now && *now <= kMaxRunes && WriteRunes(*slot, *address, ClampRunes(static_cast<double>(*now) + it->second))) {
			pendingRefunds.erase(it);
			logger::info("Rune escrow returned to save slot {}", *slot);
		}
	}

	void AddRuneEffects(EffectList& a_list)
	{
		a_list.push_back(std::make_unique<RuneChange>(
			EffectInfo{ .id = "runes.halve",
				.name = "Runen halbiert",
				.nameEn = "Runes Halved",
				.description = "Die Hälfte der gehaltenen Runen ist weg.",
				.descriptionEn = "Half of your held runes are gone.",
				.category = Category::kRunes,
				.cooldown = 180.0f,
				.pointers = kRunePointers },
			[](std::uint32_t r) { return r / 2; }));
		a_list.push_back(std::make_unique<RuneChange>(
			EffectInfo{ .id = "runes.gift",
				.name = "Runen-Geschenk (+10.000)",
				.nameEn = "Rune Gift (+10,000)",
				.description = "Der Chat spendiert Runen.",
				.descriptionEn = "Chat donates some runes.",
				.category = Category::kRunes,
				.cooldown = 180.0f,
				.pointers = kRunePointers },
			[](std::uint32_t r) { return ClampRunes(static_cast<double>(r) + 10'000.0); }));
		a_list.push_back(std::make_unique<RuneChange>(
			EffectInfo{ .id = "runes.gone",
				.name = "Runen weg",
				.nameEn = "Runes Gone",
				.description = "Alle gehaltenen Runen sind weg.",
				.descriptionEn = "You lose all your held runes.",
				.category = Category::kRunes,
				.cooldown = 300.0f,
				.pointers = kRunePointers },
			[](std::uint32_t) { return 0u; }));
		a_list.push_back(std::make_unique<RuneChange>(
			EffectInfo{ .id = "runes.double",
				.name = "Doppelte Runen",
				.nameEn = "Double Runes",
				.description = "Deine Runen werden verdoppelt.",
				.descriptionEn = "Your runes are doubled.",
				.category = Category::kRunes,
				.cooldown = 180.0f,
				.pointers = kRunePointers },
			[](std::uint32_t r) { return ClampRunes(r * 2.0); }));
		a_list.push_back(std::make_unique<RuneChange>(
			EffectInfo{ .id = "runes.lottery",
				.name = "Runen-Lotterie",
				.nameEn = "Rune Lottery",
				.description = "50/50: Runen verdoppelt – oder halbiert.",
				.descriptionEn = "50/50: runes doubled – or halved.",
				.category = Category::kRunes,
				.cooldown = 180.0f,
				.pointers = kRunePointers },
			[](std::uint32_t r) { return Rng::Int(0, 1) == 0 ? ClampRunes(r * 2.0) : r / 2; }));
		a_list.push_back(std::make_unique<RuneFlow>(
			EffectInfo{ .id = "runes.leak",
				.name = "Runen-Leck",
				.nameEn = "Rune Leak",
				.description = "Jede Sekunde gehen 2 % der Runen verloren.",
				.descriptionEn = "Lose 2% of your runes every second.",
				.category = Category::kRunes,
				.seconds = 15.0f,
				.cooldown = 120.0f,
				.groups = kRuneFlowGroup,
				.pointers = kRunePointers },
			-2.0));
		a_list.push_back(std::make_unique<RuneFlow>(
			EffectInfo{ .id = "runes.spring",
				.name = "Runenquelle",
				.nameEn = "Rune Spring",
				.description = "Jede Sekunde kommt 1 % Runen dazu.",
				.descriptionEn = "+1% runes every second.",
				.category = Category::kRunes,
				.seconds = 15.0f,
				.cooldown = 120.0f,
				.groups = kRuneFlowGroup,
				.pointers = kRunePointers },
			1.0));
		a_list.push_back(std::make_unique<RuneEscrow>());
		a_list.push_back(std::make_unique<RuneTax>());
		a_list.push_back(std::make_unique<WheelOfFortune>());
	}
}
