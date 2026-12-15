#include "Effects/Common.h"

namespace Chaos
{
	namespace
	{
		using namespace Effects;

		const std::vector<std::string_view> kHpGroup{ "hp" };
		const std::vector<std::string_view> kFpGroup{ "fp" };
		const std::vector<std::string_view> kDamageGroup{ "damage" };

		// --- instant ------------------------------------------------------------------------------

		class InstantDeath final : public Effect
		{
		public:
			InstantDeath() :
				Effect({ .id = "player.instant_death",
					.name = "Sofortiger Tod",
					.nameEn = "Instant Death",
					.description = "Sofortiger Tod. Der Chat hat entschieden.",
					.descriptionEn = "Instant death. Chat has spoken.",
					.category = Category::kPlayer,
					.cooldown = 300.0f,
					.groups = kHpGroup,
					.pointers = { Ptr::kHp } })
			{}

			void Start() override { SetOwnHp(0); }
		};

		class OneHp final : public Effect
		{
		public:
			OneHp() :
				Effect({ .id = "player.one_hp",
					.name = "Nur noch 1 HP",
					.nameEn = "Down to 1 HP",
					.description = "HP sofort auf 1 – jetzt bloß nicht getroffen werden.",
					.descriptionEn = "HP drops to 1 – better not get hit now.",
					.category = Category::kPlayer,
					.cooldown = 120.0f,
					.groups = kHpGroup,
					.pointers = { Ptr::kHp } })
			{}

			void Start() override
			{
				if (const auto hp = Get<std::int32_t>(Ptr::kHp); hp && *hp > 1) {
					SetOwnHp(1);
				}
			}
		};

		class FullHeal final : public Effect
		{
		public:
			FullHeal() :
				Effect({ .id = "player.full_heal",
					.name = "Volle Heilung",
					.nameEn = "Full Heal",
					.description = "HP sofort komplett aufgefüllt – der Chat ist gnädig.",
					.descriptionEn = "HP fully restored – chat is merciful.",
					.category = Category::kPlayer,
					.groups = kHpGroup,
					.pointers = kHpPointers })
			{}

			void Start() override
			{
				if (const auto max = Get<std::int32_t>(Ptr::kMaxHp); max && *max > 0) {
					SetOwnHp(*max);
				}
			}
		};

		class HalfHp final : public Effect
		{
		public:
			HalfHp() :
				Effect({ .id = "player.half_hp",
					.name = "Halbe HP",
					.nameEn = "Half Health",
					.description = "Die Hälfte der HP ist sofort weg.",
					.descriptionEn = "You instantly lose half your HP.",
					.category = Category::kPlayer,
					.groups = kHpGroup,
					.pointers = kHpPointers })
			{}

			void Start() override
			{
				if (const auto hp = Get<std::int32_t>(Ptr::kHp)) {
					SetOwnHp(std::max(1, *hp / 2));
				}
			}
		};

		class HpRoulette final : public Effect
		{
		public:
			HpRoulette() :
				Effect({ .id = "player.hp_roulette",
					.name = "HP-Roulette",
					.nameEn = "HP Roulette",
					.description = "Zufällige HP zwischen 1 und Maximum.",
					.descriptionEn = "Random HP between 1 and max.",
					.category = Category::kPlayer,
					.groups = kHpGroup,
					.pointers = kHpPointers })
			{}

			void Start() override
			{
				if (const auto max = Get<std::int32_t>(Ptr::kMaxHp); max && *max > 0) {
					SetOwnHp(Rng::Int(1, *max));
				}
			}
		};

		class LifeSwap final : public Effect
		{
		public:
			LifeSwap() :
				Effect({ .id = "player.life_swap",
					.name = "Lebenstausch",
					.nameEn = "Life Swap",
					.description = "HP- und FP-Anteil tauschen die Plätze.",
					.descriptionEn = "HP and FP ratios swap places.",
					.category = Category::kPlayer,
					.groups = kHpGroup,
					.pointers = { Ptr::kHp, Ptr::kMaxHp, Ptr::kFp, Ptr::kMaxFp } })
			{}

			void Start() override
			{
				const auto hp = Get<std::int32_t>(Ptr::kHp);
				const auto maxHp = Get<std::int32_t>(Ptr::kMaxHp);
				const auto fp = Get<std::int32_t>(Ptr::kFp);
				const auto maxFp = Get<std::int32_t>(Ptr::kMaxFp);
				if (!hp || !maxHp || !fp || !maxFp || *maxHp <= 0 || *maxFp <= 0) {
					return;
				}
				const double hpRatio = static_cast<double>(*hp) / *maxHp;
				const double fpRatio = static_cast<double>(*fp) / *maxFp;
				SetOwnHp(std::clamp(static_cast<int>(std::lround(fpRatio * *maxHp)), 1, *maxHp));
				Set<std::int32_t>(Ptr::kFp, std::clamp(static_cast<int>(std::lround(hpRatio * *maxFp)), 0, *maxFp));
			}
		};

		class RussianRoulette final : public Effect
		{
		public:
			RussianRoulette() :
				Effect({ .id = "player.russian_roulette",
					.name = "Russisches Roulette",
					.nameEn = "Russian Roulette",
					.description = "1 zu 6: Tod – sonst volle Heilung.",
					.descriptionEn = "1 in 6 chance to die, otherwise a full heal.",
					.category = Category::kPlayer,
					.groups = kHpGroup,
					.pointers = kHpPointers })
			{}

			void Start() override
			{
				const auto max = Get<std::int32_t>(Ptr::kMaxHp);
				if (!max) {
					return;
				}
				const bool death = Rng::Int(0, 5) == 0;
				SetOwnHp(death ? 0 : *max);
				Log(death ? "Bang!" : "Click - lucky.");
			}
		};

		// --- timed --------------------------------------------------------------------------------

		class GodMode final : public FlagEffect
		{
		public:
			GodMode() :
				FlagEffect({ .id = "player.god_mode",
							   .name = "Gottmodus",
							   .nameEn = "God Mode",
							   .description = "Unverwundbar – kein Schaden, kein Tod.",
							   .descriptionEn = "Invulnerable – no damage, no death.",
							   .category = Category::kPlayer,
							   .length = Length::kNormal,
							   .groups = kHpGroup,
							   .pointers = { Ptr::kDataFlags } },
					Ptr::kDataFlags, 0x03)  // NoDead | NoDamage
			{}
		};

		class Pacifist final : public FlagEffect
		{
		public:
			Pacifist() :
				FlagEffect({ .id = "player.pacifist",
							   .name = "Pazifist",
							   .nameEn = "Pacifist",
							   .description = "Angriffe gehen ins Leere – nur ausweichen hilft.",
							   .descriptionEn = "Your attacks do nothing – only dodging helps.",
							   .category = Category::kPlayer,
							   .length = Length::kNormal,
							   .pointers = { Ptr::kChrFlags } },
					Ptr::kChrFlags, 0x10)  // NoAttack
			{}
		};

		class NoFp final : public Effect
		{
		public:
			NoFp() :
				Effect({ .id = "player.no_fp",
					.name = "Keine FP",
					.nameEn = "No FP",
					.description = "FP bleiben auf 0 – keine Zauber, keine Kriegsasche.",
					.descriptionEn = "FP stays at 0 – no spells, no Ashes of War.",
					.category = Category::kPlayer,
					.length = Length::kNormal,
					.groups = kFpGroup,
					.pointers = { Ptr::kFp } })
			{}

			void Start() override { Tick(0.0f); }
			void Tick(float) override { Set<std::int32_t>(Ptr::kFp, 0); }
		};

		class OneHitDeath final : public Effect
		{
		public:
			OneHitDeath() :
				Effect({ .id = "player.one_hit_death",
					.name = "Ein Treffer und tot",
					.nameEn = "One Hit and You're Dead",
					.description = "HP bleiben auf 1 – jeder Treffer tötet.",
					.descriptionEn = "HP stays at 1 – a single hit kills you.",
					.category = Category::kPlayer,
					.length = Length::kShort,
					.cooldown = 120.0f,
					.groups = kHpGroup,
					.pointers = kHpPointers })
			{}

			void Start() override { Tick(0.0f); }
			void Tick(float) override
			{
				if (const auto hp = Get<std::int32_t>(Ptr::kHp); hp && *hp > 1) {
					SetOwnHp(1);
				}
			}
		};

		class Regeneration final : public Effect
		{
		public:
			Regeneration() :
				Effect({ .id = "player.regeneration",
					.name = "Regeneration",
					.nameEn = "Regeneration",
					.description = "Jede Sekunde kommen 2 % HP zurück.",
					.descriptionEn = "You regain 2% HP every second.",
					.category = Category::kPlayer,
					.length = Length::kNormal,
					.groups = kHpGroup,
					.pointers = kHpPointers })
			{}

			void Start() override { _next = NowMs() + 1000; }
			void Tick(float) override
			{
				if (NowMs() < _next) {
					return;
				}
				_next += 1000;
				const auto hp = Get<std::int32_t>(Ptr::kHp);
				const auto max = Get<std::int32_t>(Ptr::kMaxHp);
				if (hp && max && *hp > 0 && *hp < *max) {
					SetOwnHp(std::min(*max, *hp + std::max(1, *max / 50)));
				}
			}

		private:
			std::int64_t _next{ 0 };
		};

		class SecondChance final : public Effect
		{
		public:
			SecondChance() :
				Effect({ .id = "player.second_chance",
					.name = "Zweite Chance",
					.nameEn = "Second Chance",
					.description = "Solange der Effekt läuft, stehst du einmal mit 50 % HP wieder auf.",
					.descriptionEn = "While this is active you get back up once with 50% HP.",
					.category = Category::kPlayer,
					.length = Length::kNormal,
					.groups = kHpGroup,
					.pointers = { Ptr::kHp, Ptr::kMaxHp, Ptr::kDataFlags } })
			{}

			void Start() override
			{
				_previous = SetFlagBits(Ptr::kDataFlags, kNoDead, true).value_or(0);
				_protecting = true;
			}

			void Tick(float) override
			{
				if (!_protecting) {
					return;
				}
				const auto hp = Get<std::int32_t>(Ptr::kHp);
				if (!hp || *hp > 1) {
					return;
				}
				if (const auto max = Get<std::int32_t>(Ptr::kMaxHp)) {
					SetOwnHp(std::max(1, *max / 2));
				}
				Release();
				Log("back up with 50% HP");
			}

			void Stop() override
			{
				if (_protecting) {
					Release();
				}
			}

		private:
			static constexpr std::uint8_t kNoDead = 0x01;

			void Release()
			{
				_protecting = false;
				if ((_previous & kNoDead) == 0) {
					SetFlagBits(Ptr::kDataFlags, kNoDead, false);
				}
			}

			bool         _protecting{ false };
			std::uint8_t _previous{ 0 };
		};

		class FpDrain final : public Effect
		{
		public:
			FpDrain() :
				Effect({ .id = "player.fp_drain",
					.name = "FP-Abfluss",
					.nameEn = "FP Drain",
					.description = "Deine FP laufen langsam aus.",
					.descriptionEn = "Your FP keeps draining.",
					.category = Category::kPlayer,
					.length = Length::kNormal,
					.groups = kFpGroup,
					.pointers = kFpPointers })
			{}

			void Start() override { _next = NowMs(); }
			void Tick(float) override
			{
				if (NowMs() < _next) {
					return;
				}
				_next = NowMs() + 1000;
				const auto fp = Get<std::int32_t>(Ptr::kFp);
				const auto max = Get<std::int32_t>(Ptr::kMaxFp);
				if (fp && max && *fp > 0) {
					Set<std::int32_t>(Ptr::kFp, std::max(0, *fp - std::max(1, *max * 8 / 100)));
				}
			}

		private:
			std::int64_t _next{ 0 };
		};

		class InfiniteFp final : public Effect
		{
		public:
			InfiniteFp() :
				Effect({ .id = "player.infinite_fp",
					.name = "Unendlich FP",
					.nameEn = "Infinite FP",
					.description = "FP bleiben voll – zaubern ohne Ende.",
					.descriptionEn = "FP stays full – cast all you want.",
					.category = Category::kPlayer,
					.length = Length::kNormal,
					.groups = kFpGroup,
					.pointers = kFpPointers })
			{}

			void Start() override { Tick(0.0f); }
			void Tick(float) override
			{
				const auto max = Get<std::int32_t>(Ptr::kMaxFp);
				const auto fp = Get<std::int32_t>(Ptr::kFp);
				if (max && fp && *fp < *max) {
					Set<std::int32_t>(Ptr::kFp, *max);
				}
			}
		};

		// --- hits and heals -----------------------------------------------------------------------

		class DoublePain final : public HpWatchEffect
		{
		public:
			DoublePain() :
				HpWatchEffect({ .id = "player.double_pain",
					.name = "Doppelter Schmerz",
					.nameEn = "Double Pain",
					.description = "Jeder Treffer zählt doppelt.",
					.descriptionEn = "Every hit counts twice.",
					.category = Category::kPlayer,
					.length = Length::kNormal,
					.groups = kDamageGroup,
					.pointers = kHpPointers })
			{}

		protected:
			void OnDamage(int a_hp, int a_amount) override { SetHp(a_hp - a_amount); }
		};

		class ShieldWall final : public HpWatchEffect
		{
		public:
			ShieldWall() :
				HpWatchEffect({ .id = "player.shield_wall",
					.name = "Schildwall",
					.nameEn = "Shield Wall",
					.description = "Du nimmst nur halben Schaden.",
					.descriptionEn = "You take half damage.",
					.category = Category::kPlayer,
					.length = Length::kNormal,
					.groups = kDamageGroup,
					.pointers = kHpPointers })
			{}

		protected:
			void OnDamage(int a_hp, int a_amount) override { SetHp(a_hp + a_amount / 2); }
		};

		class LuckyShield final : public HpWatchEffect
		{
		public:
			LuckyShield() :
				HpWatchEffect({ .id = "player.lucky_shield",
					.name = "Glücksschild",
					.nameEn = "Lucky Shield",
					.description = "25 % Chance, dass ein Treffer nicht zählt.",
					.descriptionEn = "25% chance a hit doesn't count.",
					.category = Category::kPlayer,
					.length = Length::kNormal,
					.groups = kDamageGroup,
					.pointers = kHpPointers })
			{}

		protected:
			void OnDamage(int a_hp, int a_amount) override
			{
				if (Rng::Int(0, 3) == 0) {
					SetHp(a_hp + a_amount);
				}
			}
		};

		class CursedHealing final : public HpWatchEffect
		{
		public:
			CursedHealing() :
				HpWatchEffect({ .id = "player.cursed_healing",
					.name = "Verfluchte Heilung",
					.nameEn = "Cursed Healing",
					.description = "Jede Heilung tut weh statt zu helfen.",
					.descriptionEn = "Every heal hurts you instead.",
					.category = Category::kPlayer,
					.length = Length::kShort,
					.groups = kDamageGroup,
					.pointers = kHpPointers })
			{}

		protected:
			void OnHeal(int a_hp, int a_amount) override { SetHp(std::max(1, a_hp - 2 * a_amount)); }
		};

		// --- movement penalties -------------------------------------------------------------------

		class MovementPenalty : public PositionEffect
		{
		public:
			using PositionEffect::PositionEffect;

			void Start() override
			{
				_last = GetPosition();
				_next = NowMs() + 500;
			}

			void Tick(float) override
			{
				if (NowMs() < _next) {
					return;
				}
				const auto now = GetPosition();
				if (!now) {
					return;
				}
				_next = NowMs() + 500;
				const float moved = _last ? _last->Distance(*now) : 0.0f;
				_last = now;
				if (moved > kMaxJump) {
					return;
				}
				const double percent = PenaltyPercent(moved);
				const auto   hp = Get<std::int32_t>(Ptr::kHp);
				const auto   max = Get<std::int32_t>(Ptr::kMaxHp);
				if (percent > 0.0 && hp && max && *hp > 1) {
					SetOwnHp(std::max(1, *hp - static_cast<int>(std::ceil(*max * percent / 100.0))));
				}
			}

		protected:
			[[nodiscard]] virtual double PenaltyPercent(float a_movedMeters) const = 0;

		private:
			std::optional<Vec3> _last;
			std::int64_t        _next{ 0 };
		};

		const std::vector<std::string_view> kPenaltyPointers{ Ptr::kPosX, Ptr::kPosY, Ptr::kPosZ, Ptr::kHp, Ptr::kMaxHp };

		class KeepMoving final : public MovementPenalty
		{
		public:
			KeepMoving() :
				MovementPenalty({ .id = "player.keep_moving",
					.name = "Bleib in Bewegung!",
					.nameEn = "Keep Moving!",
					.description = "Wer stehen bleibt, verliert HP.",
					.descriptionEn = "You lose HP when standing still.",
					.category = Category::kPlayer,
					.length = Length::kShort,
					.groups = { "position" },  // unfair while frozen, rooted or thrown around
					.pointers = kPenaltyPointers })
			{}

		protected:
			double PenaltyPercent(float a_moved) const override { return a_moved < 0.3f ? 3.0 : 0.0; }
		};

		class DontMove final : public MovementPenalty
		{
		public:
			DontMove() :
				MovementPenalty({ .id = "player.dont_move",
					.name = "Nicht bewegen!",
					.nameEn = "Don't Move!",
					.description = "Jeder Schritt kostet HP.",
					.descriptionEn = "Every step costs HP.",
					.category = Category::kPlayer,
					.seconds = 10.0f,
					.groups = { "position" },  // unfair while frozen, rooted or thrown around
					.pointers = kPenaltyPointers })
			{}

		protected:
			double PenaltyPercent(float a_moved) const override { return a_moved >= 0.3f ? std::min(10.0, static_cast<double>(a_moved)) : 0.0; }
		};
	}

	void AddPlayerEffects(EffectList& a_list)
	{
		a_list.push_back(std::make_unique<InstantDeath>());
		a_list.push_back(std::make_unique<OneHp>());
		a_list.push_back(std::make_unique<FullHeal>());
		a_list.push_back(std::make_unique<GodMode>());
		a_list.push_back(std::make_unique<Pacifist>());
		a_list.push_back(std::make_unique<NoFp>());
		a_list.push_back(std::make_unique<HalfHp>());
		a_list.push_back(std::make_unique<HpRoulette>());
		a_list.push_back(std::make_unique<LifeSwap>());
		a_list.push_back(std::make_unique<RussianRoulette>());
		a_list.push_back(std::make_unique<OneHitDeath>());
		a_list.push_back(std::make_unique<Regeneration>());
		a_list.push_back(std::make_unique<SecondChance>());
		a_list.push_back(std::make_unique<FpDrain>());
		a_list.push_back(std::make_unique<InfiniteFp>());
		a_list.push_back(std::make_unique<DoublePain>());
		a_list.push_back(std::make_unique<ShieldWall>());
		a_list.push_back(std::make_unique<LuckyShield>());
		a_list.push_back(std::make_unique<CursedHealing>());
		a_list.push_back(std::make_unique<KeepMoving>());
		a_list.push_back(std::make_unique<DontMove>());
	}
}
