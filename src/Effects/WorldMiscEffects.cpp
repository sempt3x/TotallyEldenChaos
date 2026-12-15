#include "Effects/Common.h"

#include "Game/Catalogs.h"
#include "Game/GameFunctions.h"
#include "Paths.h"

namespace Chaos
{
	namespace
	{
		using namespace Effects;

		const std::vector<std::string_view> kSpeedGroup{ "speed" };

		class TimeOfDay final : public Effect
		{
		public:
			TimeOfDay(EffectInfo a_info, std::optional<int> a_hour) :
				Effect(std::move(a_info)), _hour(a_hour)
			{}

			void Start() override
			{
				const int hour = _hour.value_or(Rng::Int(0, 23));
				if (Game::SetTimeOfDay(hour, 0)) {
					Log(std::format("time of day set to {}:00", hour));
				} else {
					Warn("time of day could not be set");
				}
			}

		private:
			std::optional<int> _hour;
		};

		class AnimationSpeed final : public Effect
		{
		public:
			AnimationSpeed(EffectInfo a_info, float a_speed) :
				Effect(std::move(a_info)), _speed(a_speed)
			{}

			void Start() override { Tick(0.0f); }
			void Tick(float) override { Set<float>(Ptr::kAnimSpeed, _speed); }
			void Stop() override { Set<float>(Ptr::kAnimSpeed, 1.0f); }

		private:
			float _speed;
		};

		class Speedrunner final : public Effect
		{
		public:
			Speedrunner() :
				Effect({ .id = "misc.speedrunner",
					.name = "Speedrunner",
					.nameEn = "Speedrunner",
					.description = "Any%-Modus: alles 1,6-mal so schnell und Ausdauer ohne Ende.",
					.descriptionEn = "Any% mode: everything 1.6× faster and endless stamina.",
					.category = Category::kMisc,
					.length = Length::kNormal,
					.groups = { "speed", "stamina" },
					.pointers = { Ptr::kAnimSpeed, Ptr::kDataFlags } })
			{}

			void Start() override
			{
				_wasSet = SetFlagBits(Ptr::kDataFlags, kNoStamina, true).value_or(0) != 0;
				Tick(0.0f);
			}

			void Tick(float) override
			{
				Set<float>(Ptr::kAnimSpeed, 1.6f);
				SetFlagBits(Ptr::kDataFlags, kNoStamina, true);
			}

			void Stop() override
			{
				Set<float>(Ptr::kAnimSpeed, 1.0f);
				if (!_wasSet) {
					SetFlagBits(Ptr::kDataFlags, kNoStamina, false);
				}
			}

		private:
			static constexpr std::uint8_t kNoStamina = 0x08;
			bool                          _wasSet{ false };
		};

		class RandomAnimation final : public Effect
		{
		public:
			RandomAnimation() :
				Effect({ .id = "misc.random_animation",
					.name = "Zufällige Animation",
					.nameEn = "Random Animation",
					.description = "Alle paar Sekunden macht die Figur etwas Zufälliges – stolpern, fliegen, Gesten …",
					.descriptionEn = "Every few seconds the character does something random – stumbling, flying, gestures …",
					.category = Category::kMisc,
					.length = Length::kShort,
					.cooldown = 90.0f,
					.groups = { "position" },
					.patterns = { "PlayAnimation", "WorldChrMan" } })
			{}

			void Start() override
			{
				_next = 0;
				Tick(0.0f);
			}

			void Tick(float) override
			{
				if (NowMs() < _next) {
					return;
				}
				_next = NowMs() + 4000;
				for (int attempt = 0; attempt < 3; ++attempt) {
					const auto name = Rng::Pick(Catalogs::Animations());
					if (Game::PlayAnimation(name)) {
						logger::debug("Effect '{}': {}", Info().id, Paths::ToUtf8(name));
						return;
					}
				}
				Warn("no animation could be played");
			}

			void Stop() override { Game::PlayAnimation(Catalogs::kIdleAnimation); }

		private:
			std::int64_t _next{ 0 };
		};

		// animation speed that follows a curve over time
		class SpeedCurve final : public Effect
		{
		public:
			using Curve = std::function<float(double a_seconds)>;

			SpeedCurve(EffectInfo a_info, Curve a_curve) :
				Effect(std::move(a_info)), _curve(std::move(a_curve))
			{}

			void Start() override
			{
				_start = NowMs();
				Tick(0.0f);
			}

			void Tick(float) override
			{
				const float speed = std::clamp(_curve((NowMs() - _start) / 1000.0), 0.2f, 3.0f);
				Set<float>(Ptr::kAnimSpeed, speed);
			}

			void Stop() override { Set<float>(Ptr::kAnimSpeed, 1.0f); }

		private:
			Curve        _curve;
			std::int64_t _start{ 0 };
		};

		class RandomBlessing final : public Effect
		{
		public:
			RandomBlessing() :
				Effect({ .id = "misc.random_blessing",
					.name = "Segen oder Fluch",
					.nameEn = "Random Blessing / Curse",
					.description = "Zufällig etwas Gutes – oder etwas Schlechtes.",
					.descriptionEn = "A random good or bad effect.",
					.category = Category::kMisc,
					.pointers = { Ptr::kHp, Ptr::kMaxHp, Ptr::kFp, Ptr::kMaxFp, Ptr::kRunes } })
			{}

			void Start() override
			{
				const auto hp = Get<std::int32_t>(Ptr::kHp);
				const auto maxHp = Get<std::int32_t>(Ptr::kMaxHp);
				const auto maxFp = Get<std::int32_t>(Ptr::kMaxFp);
				const auto runes = Get<std::uint32_t>(Ptr::kRunes);
				if (!hp || !maxHp || !maxFp || !runes) {
					Warn("values not readable");
					return;
				}
				std::string_view result;
				switch (Rng::Int(0, 5)) {
				case 0:
					SetOwnHp(*maxHp);
					result = "blessing: full HP";
					break;
				case 1:
					Set<std::int32_t>(Ptr::kFp, *maxFp);
					result = "blessing: full FP";
					break;
				case 2:
					Set<std::uint32_t>(Ptr::kRunes, ClampRunes(static_cast<double>(*runes) + 5000.0));
					result = "blessing: +5000 runes";
					break;
				case 3:
					SetOwnHp(std::max(1, *hp / 2));
					result = "curse: half HP";
					break;
				case 4:
					Set<std::int32_t>(Ptr::kFp, 0);
					result = "curse: no FP";
					break;
				default:
					Set<std::uint32_t>(Ptr::kRunes, *runes - *runes / 4);
					result = "curse: -25% runes";
					break;
				}
				Log(result);
			}
		};

		class Nothing final : public Effect
		{
		public:
			Nothing() :
				Effect({ .id = "misc.nothing",
					.name = "Nichts",
					.nameEn = "Nothing",
					.description = "Es passiert … nichts.",
					.descriptionEn = "Nothing happens.",
					.category = Category::kMisc,
					.cooldown = 30.0f })
			{}

			void Start() override {}
		};
	}

	void AddWorldEffects(EffectList& a_list)
	{
		const std::vector<std::string_view> timePatterns{ "WorldAreaTime" };
		a_list.push_back(std::make_unique<TimeOfDay>(
			EffectInfo{ .id = "world.time_midnight",
				.name = "Plötzlich Mitternacht",
				.nameEn = "Sudden Midnight",
				.description = "Die Uhr springt auf 0:00 – Nachtgegner inklusive.",
				.descriptionEn = "The clock jumps to 0:00 – night enemies included.",
				.category = Category::kWorld,
				.cooldown = 120.0f,
				.groups = { "time" },
				.patterns = timePatterns },
			0));
		a_list.push_back(std::make_unique<TimeOfDay>(
			EffectInfo{ .id = "world.time_noon",
				.name = "Plötzlich Mittag",
				.nameEn = "Sudden Noon",
				.description = "Die Uhr springt auf 12:00 – Sonne satt.",
				.descriptionEn = "The clock jumps to 12:00 – full sunshine.",
				.category = Category::kWorld,
				.cooldown = 120.0f,
				.groups = { "time" },
				.patterns = timePatterns },
			12));
		a_list.push_back(std::make_unique<TimeOfDay>(
			EffectInfo{ .id = "world.time_random",
				.name = "Zeitsprung",
				.nameEn = "Time Warp",
				.description = "Die Uhr springt auf eine zufällige Tageszeit.",
				.descriptionEn = "The clock jumps to a random time of day.",
				.category = Category::kWorld,
				.cooldown = 120.0f,
				.groups = { "time" },
				.patterns = timePatterns },
			std::nullopt));

		// --- misc ---------------------------------------------------------------------------------
		a_list.push_back(std::make_unique<AnimationSpeed>(
			EffectInfo{ .id = "misc.slow_motion",
				.name = "Zeitlupe",
				.nameEn = "Slow Motion",
				.description = "Der Spieler bewegt sich nur mit halber Geschwindigkeit.",
				.descriptionEn = "The player moves at half speed.",
				.category = Category::kMisc,
				.length = Length::kNormal,
				.groups = kSpeedGroup,
				.pointers = { Ptr::kAnimSpeed } },
			0.5f));
		a_list.push_back(std::make_unique<AnimationSpeed>(
			EffectInfo{ .id = "misc.turbo",
				.name = "Turbo",
				.nameEn = "Turbo",
				.description = "Alles, was der Spieler tut, läuft 1,8-mal so schnell.",
				.descriptionEn = "Everything the player does runs 1.8× faster.",
				.category = Category::kMisc,
				.length = Length::kNormal,
				.groups = kSpeedGroup,
				.pointers = { Ptr::kAnimSpeed } },
			1.8f));
		a_list.push_back(std::make_unique<Speedrunner>());
		a_list.push_back(std::make_unique<RandomAnimation>());
		a_list.push_back(std::make_unique<SpeedCurve>(
			EffectInfo{ .id = "misc.wavy_time",
				.name = "Wellenzeit",
				.nameEn = "Wavy Time",
				.description = "Langsam, dann schnell, dann wieder langsam.",
				.descriptionEn = "Slow, then fast, then slow again.",
				.category = Category::kMisc,
				.length = Length::kNormal,
				.groups = kSpeedGroup,
				.pointers = { Ptr::kAnimSpeed } },
			[](double t) { return static_cast<float>(1.1 - 0.6 * std::cos(t * 2.0 * std::numbers::pi / 8.0)); }));
		a_list.push_back(std::make_unique<SpeedCurve>(
			EffectInfo{ .id = "misc.battle_fever",
				.name = "Kampfrausch",
				.nameEn = "Battle Fever",
				.description = "Je weniger HP, desto schneller bist du.",
				.descriptionEn = "The lower your HP, the faster you are.",
				.category = Category::kMisc,
				.length = Length::kNormal,
				.groups = kSpeedGroup,
				.pointers = { Ptr::kAnimSpeed, Ptr::kHp, Ptr::kMaxHp } },
			[](double) {
				const auto hp = Offsets::Get<std::int32_t>(Ptr::kHp);
				const auto max = Offsets::Get<std::int32_t>(Ptr::kMaxHp);
				if (!hp || !max || *max <= 0) {
					return 1.0f;
				}
				return 1.0f + (1.0f - std::clamp(static_cast<float>(*hp) / static_cast<float>(*max), 0.0f, 1.0f));
			}));
		a_list.push_back(std::make_unique<RandomBlessing>());
		a_list.push_back(std::make_unique<Nothing>());
	}
}
