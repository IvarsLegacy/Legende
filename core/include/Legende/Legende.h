// Legende core: engine-independent logic (no Skyrim headers). The SKSE plugin feeds game facts in.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace Legende
{
	// ---------------------------------------------------------------- basics
	enum class Hold : std::uint8_t { WR, FK, RE, HA, HJ, PA, WI, EM, RI, SO, Count, All = 254, None = 255 };
	constexpr std::size_t kHolds = static_cast<std::size_t>(Hold::Count);
	const char* HoldCode(Hold h);
	Hold        HoldFromCode(const std::string& c);

	enum class Vis : std::uint8_t { Public, Rumor, Secret };
	enum class WarSide : std::uint8_t { None, Imperial, Stormcloak };

	struct Axes  // Skyrim Reputation axes
	{
		float fame = 0, aedric = 0, daedric = 0, law = 0, crime = 0, dependability = 0, ambition = 0;
		Axes& operator+=(const Axes& o);
		Axes  operator*(float f) const;
		// Moral contribution of these axes: faith + law + character/2 (concept 1.1)
		float MoralScore() const { return (aedric - daedric) + (law - crime) + 0.5f * (dependability - ambition); }
	};

	struct NewsSpec
	{
		Hold                     origin = Hold::None;
		float                    brisanz = 0;   // 0..100
		std::uint8_t             reach = 0;     // 0 local .. 4 beyond Skyrim
		Vis                      vis = Vis::Public;
		std::vector<std::string> topics;
		float                    halfLifeDays = 30;
		bool                     witnessedOnly = false;
		bool                     isNews() const { return brisanz > 0; }
	};

	// Listener faction flags (resolved by the game adapter)
	enum FactionFlag : std::uint32_t
	{
		kFacForsworn = 1 << 0, kFacThalmor = 1 << 1, kFacThieves = 1 << 2, kFacDarkBrotherhood = 1 << 3,
		kFacVampire = 1 << 4, kFacDawnguard = 1 << 5, kFacSilverHand = 1 << 6, kFacGuard = 1 << 7,
		kFacVigilant = 1 << 8, kFacCompanions = 1 << 9, kFacCollege = 1 << 10, kFacBandit = 1 << 11,
		kFacImperial = 1 << 12, kFacStormcloak = 1 << 13
	};
	std::uint32_t FactionFlagFromName(const std::string& editorId);

	enum class Role : std::uint8_t { Commoner, Innkeeper, Bard, Guard, Merchant, Courtier, Jarl, Priest, Child, Beggar, Farmer, Miner, Hermit, Prisoner, Count };
	Role RoleFromName(const std::string& n);

	// Heartbound personalities (same order as HB.h Pers)
	enum class Pers : std::uint8_t { Shy, Passionate, Romantic, Playful, Proud, Devoted, Bold, Infatuated, Count };

	struct Listener
	{
		std::uint32_t formId = 0;
		Hold          hold = Hold::None;
		Role          role = Role::Commoner;
		float         goodness = 0.3f;  // own alignment -1 (evil) .. +1 (saintly)
		float         faith = 1.0f;     // devotion multiplier for daedric/divine topics
		WarSide       side = WarSide::None;
		std::uint32_t factions = 0;
		bool          isChild = false;
		Pers          pers = Pers::Shy;
		float         boldness = 0.5f;  // 0 timid .. 1 confrontational (e.g. from Confidence AV)
		bool          canSeePlayerFace = true;
	};

	// ---------------------------------------------------------------- data (loaded from JSON)
	struct Condition
	{
		enum class Kind : std::uint8_t { Completed, StageDone, Dead, Global, Var, Not, Any, Raw } kind = Kind::Completed;
		std::string            plugin, formId, name, op, value;  // form (plugin+id) or global/var name
		int                    stage = 0;
		bool                   flag = true;  // dead==true etc.
		std::vector<Condition> sub;          // for Not / Any
	};
	struct Branch
	{
		std::vector<Condition>   when;
		Axes                     axes;
		std::vector<std::string> flags;
	};
	struct QuestDef
	{
		std::string         edid, name, plugin, formId;
		NewsSpec            news;
		std::vector<Branch> branches;
	};
	struct KillRule
	{
		std::string              id;
		bool                     isGuard = false, isCivilian = false;
		std::vector<std::string> factions, races;
		float                    moral = 0;
		Axes                     axes;
		int                      dailyCap = 0;
		std::optional<NewsSpec>  news;
		std::string              nickname;
	};
	struct ActRule
	{
		std::string             id;
		float                   moral = 0;
		Axes                    axes;
		int                     dailyCap = 0;
		std::optional<NewsSpec> news;
	};
	struct TopicRule
	{
		std::array<float, kHolds>            holdRel{};  // 0 = not set
		float                                starRel = 1.0f;
		bool                                 byWarSide = false;
		WarSide                              side = WarSide::None;
		bool                                 faithMultiplier = false;
		std::vector<std::pair<std::uint32_t, int>> factionStance;  // flag -> +1/-1
		std::array<float, static_cast<std::size_t>(Role::Count)> roleRel{};
		int                                  stance = 0;     // +1 everyone approves (paid praise), -1 everyone condemns; 0 = from the deed
		bool                                 dark = false;   // a story people fear or hate you for (murder, cannibalism ...): rumour attacks
	};
	struct TitleDef
	{
		std::string id, name, kind, tone;
		int         price = 0, minFame = 0;
		std::optional<int> minMoral, maxMoral;
		std::string questDone;                       // when.quest
		std::map<std::string, int> stats;            // when.stat
		std::vector<std::string>   anyQuests;        // when.any.quest: alternatives (Tamriel Renown "or" unlocks)
		std::map<std::string, int> anyStats;         // when.any.stat
		std::optional<int> moralAtLeast, moralAtMost; // when.moral (sign decides)
		std::string side;
		float       fadeDays = 0;
		bool        suffix = false;
		bool        dragon = false;   // 1.3.4: takes the player for the Dragonborn / a dragon slayer (Settings::dragonTalk)
	};
	// Skyrim Reputation (Improved) stat contributions, data/srstats.json. One rule = one term of SR's SetTotal<Axis>Score:
	//   value = sum(weight * stat) / div (truncated like SR's "as Int" if truncate), then min(value, cap) when cap > 0,
	//   then value * mult / nom * sign, added to the axis; each axis sum is multiplied by SR Improved's SRT<Axis>Mult.
	// stat names: "game:<QueryStat name>" (see Core::GameStat) or plain core stats such as "skill:OneHanded".
	struct SrStatRule
	{
		std::string                                id, axis;
		std::vector<std::pair<std::string, float>> terms;  // stat -> weight
		float                                      div = 1, mult = 1, nom = 1, sign = 1;
		int                                        cap = 0;
		bool                                       truncate = false;
		bool                                       racism = false;  // a race prejudice term: scaled by Settings::racism
	};
	struct SrStats
	{
		std::vector<SrStatRule> rules;
		std::map<std::string, float> axisMult;      // fame, aedric, ... (SRT<Axis>Mult, default 1)
		std::set<std::string> keptUnderCowl;        // QueryStat names SR Improved does NOT subtract while the Gray Cowl is worn
		// Thalmor enemy (SR_Factions_Dragonborn_Scr2, Improved): kills * killMult + quest enemy points * questMult > threshold
		float thalmorKillMult = 0.1f, thalmorQuestMult = 1.0f, thalmorThreshold = 5.0f;
		std::vector<std::string> thalmorFactions;
	};

	struct World
	{
		std::array<float, kHolds>                       hub{};
		std::array<std::array<int, kHolds>, kHolds>     hops{};  // computed
		std::array<WarSide, kHolds>                     side{};
		float daysPerHop[3] = { 1, 3, 7 };       // fast, normal, slow
		float saturation[3] = { 0.25f, 1, 3 };
		float visFactor[3] = { 1, 0.45f, 0 };
		int   reachMaxHops[5] = { 0, 0, 1, 3, 9 };
		float listenerBase = 0.55f;
		std::array<float, static_cast<std::size_t>(Role::Count)> roleMult{};
	};
	struct Data
	{
		World                                      world;
		std::vector<QuestDef>                      quests;
		std::unordered_map<std::string, std::size_t> questIndex;  // lower-case edid
		std::vector<KillRule>                      kills;
		std::vector<ActRule>                       acts;
		std::unordered_map<std::string, TopicRule> topics;
		std::vector<TitleDef>                      titles;
		SrStats                                    srStats;
		const QuestDef*                          Quest(const std::string& edid) const;
		const ActRule*                             Act(const std::string& id) const;
		// Loads quests.json, deeds.json, world.json, topics.json, titles.json, srstats.json from a folder. Returns error text or empty.
		std::string LoadFolder(const std::string& folder);
	};

	// ---------------------------------------------------------------- state
	struct Deed
	{
		std::uint32_t              id = 0;
		std::string                key;      // quest edid / kill rule id / act id
		double                     day = 0;  // GameDaysPassed when it happened
		NewsSpec                   news;
		Axes                       axes;
		float                      moral = 0;     // direct ETHOS points
		float                      fameAtTime = 0;
		std::vector<std::uint32_t> witnesses;     // actor form ids who saw it (max 24)
		bool                       surfaced = false;  // a secret that became known
		double                     spreadFrom = 0;    // day the news started to spread (= day, or when a secret surfaced)
	};

	struct Settings  // module switches (INI)
	{
		bool moral = true, transformation = true, outcast = true, news = true, standing = true, greetings = true,
		     titles = true, gameEffects = true, factionsLetters = true, vampireWerewolf = true, npcBehavior = true, rumourAttacks = true,
		     relationships = true, rewards = true, notifications = true,
		     remarks = true,  // unvoiced remarks as a subtitle line
		     estateRaids = true,  // 1.1: raiders hit unguarded property
		     barterShared = false,  // not in the INI: set by the DLL when Economy Overhaul is loaded and its link is on
		     contracts = true,    // 1.2: contracts from the Jarl and the guilds, by courier
		     dragonTalk = true;   // 1.3.4 (Nexus, Alternate Start): people call you Dragonborn / speak of your dragons (INI DragonbornComments)
		bool statistics = true;     // ETHOS statistics (MCM switch; switching off clears them, like ETHOS)
		float axisToMoral = 4.0f;   // one axis point = 4 moral points
		float necromancyPenalty = 6.0f;  // 1.3.4 (Nexus): moral cost of being seen raising the dead (was 16), INI [Tuning]
		float fameScale = 1.0f;
		float remarkVolume = 1.0f;  // 1.2.1: volume of the voiced remarks as you pass (Legende.ini [Tuning] RemarkVolume, percent)
		float racism = 1.0f;        // how strongly Skyrim judges the player's race (SR Improved SRTRacismMult; 0 = off)
	};

	struct State
	{
		float                                   ethos = 0;  // accumulated direct moral points (kills/acts)
		Axes                                    axes;       // accumulated SR axes
		float                                   fame = 0;   // 0..1000
		bool                                    outcast = false;
		std::vector<Deed>                       deeds;
		std::uint32_t                           nextDeedId = 1;
		std::set<std::string>                   questsDone;   // lower-case edid
		std::map<std::string, std::int32_t>     stats;        // counters (kills by rule, thefts, ...)
		std::map<std::string, std::pair<double, int>> dailyCount;  // key -> (day, count)
		std::string                             activeTitle;
		std::set<std::string>                   ownedTitles;  // bought or earned
		std::map<std::string, double>           nicknameLastTrigger;
		std::map<std::string, std::string>      warSide;      // "civilwar" -> imperial/stormcloak; "dlc1" -> dawnguard/vampire
	};

	// ---------------------------------------------------------------- results
	enum class Level : std::uint8_t { Unknown, Newcomer, Neutral, Disliked, Liked, Hated, Admired, Feared, Worshipped };
	const char* LevelName(Level l);

	struct Appearance  // what the listener sees right now (ETHOS transformation, Heartbound dirt, ...)
	{
		int   ethosPhase = 0;      // 0..8, sign by moral
		bool  halo = false, horns = false, glowingEyes = false;
		bool  hooded = false;      // helmet/hood hides face from strangers
		bool  grayCowl = false;    // Gray Cowl of Nocturnal (SR Improved): the Gray Fox persona, nobody knows it is you
		bool  bloody = false;      // fresh blood
		bool  beastForm = false;
		float dirt = 0;            // 0..1
	};

	struct PersonalRelation  // from Heartbound (or vanilla relationship rank when Heartbound is absent)
	{
		bool  exists = false;
		float aff = 0;        // -100..100
		float trust = 0;      // 0..100
		float hoursTogether = 0;
		int   stage = 0;      // HB Stage 0 Stranger .. 6 Married
		int   vanillaRank = 0;
	};

	struct Judgement
	{
		Level level = Level::Unknown;
		float score = 0;        // -1..1 final attitude
		float reputation = 0;   // -1..1 from hearsay only
		float familiarity = 0;  // how much this NPC knows of you
		float fear = 0;         // 0..1
		float acquaintance = 0; // 0..1 personal experience weight
		int   deedsKnown = 0;
		std::uint32_t headlineDeed = 0;  // the deed this NPC would talk about
	};

	struct RelationshipMod  // fed into Heartbound Charm()/Attraction()/Evaluate()
	{
		float charm = 0;           // added to Charm (HB range ~0..100)
		float attraction = 0;      // added to Attraction
		float initiativeMult = 1;  // HB_Initiative / admirer approach chance
		float firstAff = 0;        // starting affection on first meeting
		float firstTrust = 0;
		float weight = 1;          // 1 - acquaintance (already applied)
		float friendliness = 0;    // reputation as a friend, apart from romance (rogues like a bad name in a mate), -10..10
	};

	// a story about the player's relationships that this NPC knows (Heartbound reads these: Legende_GetHeardStories)
	struct HeardStory
	{
		std::uint32_t deedId = 0;
		std::string   act;              // deed key: affair_discovered, infidelity, partner_mistreated, ...
		float         strength = 0;     // 0..1: how firmly this NPC believes it (seen = by age only)
		double        day = 0;          // when it happened
		std::uint32_t about = 0;        // the person it concerns (betrayed partner, mistreated friend), 0 = nobody in particular
		bool          witnessed = false;
	};

	enum class Behavior : std::uint8_t { None, Admire, FanFollow, ChildFollow, Curious, Whisper, Mock, Contempt, ThrowRotten, Fear, StepAside, Suspicion, Hostile, Mob, Worry,
	                              Bow, Kneel, Wave, Salute, Pray, Beg, Bless, Count };
	const char* BehaviorName(Behavior b);
	inline bool IsMover(Behavior b) { return b == Behavior::FanFollow || b == Behavior::ChildFollow || b == Behavior::Mob || b == Behavior::Hostile || b == Behavior::Worry; }

	struct BehaviorContext
	{
		bool  playerInCombat = false, npcInCombat = false, npcInDialogue = false, npcInScene = false, npcQuestBusy = false;
		bool  npcEssential = false;  // quest people: they may clap, bow or whisper, but never follow, flee or attack
		bool  playerBadlyHurt = false;
		int   activeReactors = 0;     // NPCs currently running a reaction package nearby
		int   maxReactors = 12;   // standing reactions at once (Skyrim Reputation let up to 14-15 react together; user 23.12.)
		int   activeMovers = 0;   // of them: following, coming over, attacking
		int   maxMovers = 4;
		double now = 0;
		double npcLastReaction = -1;  // day of this NPC's last reaction
		float cooldownHours = 6;
		bool  playerOutcast = false;
		bool  playerThaneHere = false;  // thane of the hold this NPC lives in
		int   playerGold = 0;
		float darkRumour = 0;           // 0..1: how strongly a dark story about the player goes round in this NPC's hold
		bool  rumourAttackOk = false;   // no rumour attack here today yet, not in an inn
	};

	// a story about the player that people fear or hate (Effects > Rumours)
	struct DarkRumour
	{
		std::string   kind;        // "vampire", "werewolf" or "deed"
		std::uint32_t deedId = 0;  // kind "deed"
		float         strength = 0;  // 0..1
	};
	// a paid rumour on its way: settles a day after it was paid
	struct PendingRumour
	{
		std::string target;  // "vampire", "werewolf", "deed:<id>", "praise"
		Hold        hold = Hold::None;
		int         tier = 1, chance = 0;
		double      due = 0;
	};

	struct GameEffects
	{
		float barterBuyMult = 1, barterSellMult = 1;
		int   barterBand = 3;      // 0 best .. 6 worst, perk LGD_BarterBand<n> in Legende.esp
		bool  barterHalved = false; // another economy mod moves prices too (Economy Overhaul): perk LGD_BarterBandHalf<n>, half the effect
		float speechPenalty = 0;   // part of speechBonus a hood hides (Tamriel Renown)
		float fleeChance = 0;      // non-combatants fleeing on sight
		bool  guardsHostile = false;
		float sneakBonus = 0, pickpocketBonus = 0, speechBonus = 0;
		float shoutCooldownMult = 1;
	};

	// Resolves quest conditions against the running game (implemented by the plugin, or by tests).
	struct GameQuery
	{
		std::function<bool(const std::string& plugin, const std::string& id, int stage)> stageDone;
		std::function<bool(const std::string& plugin, const std::string& id)>            questCompleted;
		std::function<bool(const std::string& plugin, const std::string& id)>            isDead;
		std::function<float(const std::string& plugin, const std::string& id, const std::string& name)> global;
		std::function<std::string(const std::string& name)>                             var;
	};

	struct KillInfo
	{
		std::uint32_t            victimId = 0;
		bool                     isGuard = false, isNPC = false, wasHostileBeforeCombat = false;
		bool                     hostileAtDeath = false;           // ETHOS: IsHostileToActor(player) when it died
		std::vector<std::string> factions, races, keywords;  // editor ids
		float                    iniRulePoints = 0;           // ETHOS user INI rules (summed by plugin)
		Hold                     where = Hold::None;
		std::vector<std::uint32_t> witnesses;
	};

	// ETHOS statistics: same ids and order as ETHOS StatisticsDefinitions::StatId (Papyrus GetStat(id) uses these numbers)
	inline constexpr const char* kEthosStats[] = {
		"TotalKills", "TheftsCommitted",
		"BanditsKilled", "ForswornKilled", "VampiresKilled", "WarlocksKilled", "NecromancersKilled", "GuardsKilled", "CiviliansKilled",
		"DraugrKilled", "SkeletonsKilled", "DragonPriestsKilled",
		"FalmerKilled", "ChaurusKilled", "SpidersKilled",
		"TrollsKilled", "GiantsKilled", "SabreCatsKilled", "IceWraithsKilled",
		"SpriggansKilled", "HagravensKilled",
		"DremoraKilled", "AtronachsKilled",
		"DragonsKilled", "WerewolvesKilled",
		"AnimalsKilled", "ChickensRabbitsKilled", "DogsKilled", "FoxesKilled", "DeerKilled", "GoatsKilled", "CowsKilled", "HorsesKilled" };
	inline constexpr int kEthosStatCount = static_cast<int>(sizeof(kEthosStats) / sizeof(kEthosStats[0]));
	const std::vector<std::string>& EthosStatFactions();  // factions the plugin must report in KillInfo for the statistics
	inline std::string EthosStat(int id) { return (id >= 0 && id < kEthosStatCount) ? std::string("ethos:") + kEthosStats[id] : std::string(); }

	// ---------------------------------------------------------------- the core
	class Core
	{
	public:
		bool disguised = false;    // runtime: Gray Cowl worn -> deeds belong to the Gray Fox, not to the player
		bool maskedOutlaw = false; // runtime (ShadowMask installed): mask worn -> deeds belong to the masked outlaw until unmasked
		std::function<void()> onChanged;  // runtime: called after a deed or a title change (the DLL re-checks NPCs then, no polling)
		Data     data;
		State    state;
		Settings settings;

		// moral -------------------------------------------------------------
		// Everything that reads axes or fame goes through these: base (deeds/quests, state.axes / state.fame) + the
		// Skyrim Reputation stat block (StatAxes), which is recomputed from the current statistics and never accumulated.
		Axes  StatAxes() const;              // SR stat contributions (data/srstats.json)
		Axes  TotalAxes() const;             // state.axes + StatAxes(); stat terms cannot push crime below 0 (SR clamps at 0)
		float Fame() const;                  // state.fame + StatAxes().fame * kStatFamePoints, 0..1000
		static constexpr float kStatFamePoints = 2.0f;  // one SR fame point = 2 Legende fame (same as a deed's axes.fame in GainFame)
		float Moral() const;                 // -500..500
		int   OverlayPhase() const;          // ETHOS: 0 neutral, 1..8 by |moral|, sign = good/evil
		bool  UpdateOutcast();               // hysteresis -400 / -350, returns true if changed

		// recording deeds ------------------------------------------------------
		// Checks a quest's branches; when one matches and the quest was not yet counted, records it. Returns deed id or 0.
		std::uint32_t CheckQuest(const std::string& edid, const GameQuery& q, double now, Hold where = Hold::None);
		std::uint32_t RecordKill(const KillInfo& k, double now);
		void NecromancyCost(float& moral, Axes& axes) const;  // 1.3.4: necromancy_seen from settings.necromancyPenalty
		std::uint32_t RecordAct(const std::string& actId, double now, Hold where, const std::vector<std::uint32_t>& witnesses, float amount = 0,
		                        const Axes* axes = nullptr);  // axes: instead of the act's own (1.3.1 AFDI: its per-artifact values)
		// ShadowMask: a guard saw the player take the mask off - the outlaw's deeds become the player's, and that is news
		int           UnmaskOutlaw(double now, Hold where, const std::vector<std::uint32_t>& witnesses);
		// ETHOS theft monitor: items taken that belong to someone else (seen or not). One theft = one pickup event.
		std::uint32_t RecordTheft(int items, double now, Hold where, const std::vector<std::uint32_t>& witnesses);
		std::uint32_t AddDeed(Deed d);   // low level

		// statistics -----------------------------------------------------------
		// ETHOS statistics live under "ethos:<StatName>" (see EthosStat); other counters as before
		void          AddStat(const std::string& key, double now, int add = 1) { Count(key, now, add); }
		std::int32_t  Stat(const std::string& key) const;
		void          ResetEthosStats();
		// engine statistics (names as Game.QueryStat, e.g. "Quests Completed"), stored as "game:<name>".
		//  AddGameStat: counted by the DLL from game events; not counted while disguised unless SR Improved keeps the stat.
		//  SetGameStat: polled value (Papyrus QueryStat); while disguised a baseline is kept and the gain is subtracted later
		//               (SR Improved SRTStatTracker). Returns how much the raw value rose since the last poll (0 the first time).
		//  SeedGameStat: QueryStat once per save for an event-counted stat, so older saves do not start at 0.
		//  GameStat: the effective value (raw minus what was gathered under the Gray Cowl).
		void          AddGameStat(const std::string& name, double now, int add = 1);
		int           SetGameStat(const std::string& name, int value);
		void          SeedGameStat(const std::string& name, int value);
		std::int32_t  GameStat(const std::string& name) const;
		// Skyrim Reputation Improved: Thalmor turn hostile when kills * 0.1 + quest enemy points > 5
		float         ThalmorEnemyScore() const;
		bool          ThalmorEnemy() const { return ThalmorEnemyScore() > data.srStats.thalmorThreshold; }
		// ETHOS RewardSystem: gold for a kill. kind 0 good deed, 1 evil deed, 2 guard. 0 = none.
		int           KillReward(int kind) const;
		void          WitnessSecret(std::uint32_t deedId, std::uint32_t witness, double now);  // secret surfaces

		// knowledge ----------------------------------------------------------
		float Coverage(const Deed& d, Hold listenerHold, double now) const;  // share of a hold's people who heard
		bool  HasHeard(const Deed& d, const Listener& l, double now) const;
		float Weight(const Deed& d, double now) const;                       // memory decay 0..1
		float Relevance(const Deed& d, const Listener& l) const;
		float Valence(const Deed& d, const Listener& l) const;                // how this listener judges it (moral points)

		// opinions -----------------------------------------------------------
		float     HoldStanding(Hold h, double now) const;  // -100..100 (Ansehen)
		Judgement Judge(const Listener& l, const PersonalRelation& p, const Appearance& a, double now) const;
		RelationshipMod Relationship(const Judgement& j, const Listener& l, const Appearance& a) const;
		Behavior  ChooseBehavior(const Judgement& j, const Listener& l, const Appearance& a, const BehaviorContext& c) const;
		GameEffects Effects(Hold currentHold, double now) const;

		// rumours -------------------------------------------------------------
		// Paid rumours (Fable): a bard, innkeeper or beggar spreads your version. It settles a day later with a chance;
		// whoever is caught paying for stories makes the bribe the story. Dark rumours make bold people attack.
		static int  RumourPrice(int tier);                                        // tier 1..3
		static int  RumourChance(int tier, Role spreader, bool capital);          // percent
		static int  RumourCaughtChance(Role spreader);                            // percent
		std::vector<DarkRumour>    DarkRumours(Hold h, double now) const;         // dark deeds known in a hold (>= 30 %)
		std::vector<PendingRumour> PendingRumours() const;
		// target: "vampire" | "werewolf" | "deed:<id>" | "praise"; false (why) if one is already on its way or the target is unknown
		bool StartRumour(const std::string& target, int tier, Role spreader, Hold h, bool capital, double now, std::string& why);
		std::vector<std::string> SettleRumours(double now);                       // due rumours -> messages for the player

		// relationship stories (Heartbound): deeds with a love / betrayal / friendship topic
		static bool IsRelationshipDeed(const Deed& d);
		std::vector<HeardStory> StoriesHeard(const Listener& l, double now) const;
		std::vector<DarkRumour> Gossip(Hold h, double now) const;  // bad relationship stories going round in a hold (no attacks)
		void          SetAbout(std::uint32_t deedId, std::uint32_t who);   // kept in state.stats ("about:<id>"), no save format change
		std::uint32_t About(std::uint32_t deedId) const;

		// titles -------------------------------------------------------------
		std::vector<std::string> UnlockedTitles(double now) const;
		std::vector<std::string> ActiveNicknames(double now) const;
		bool BuyTitle(const std::string& id, int& gold, std::string& why);
		bool SetActiveTitle(const std::string& id, double now);
		std::string AddressFor(const Judgement& j, const Listener& l, double now) const;  // how this NPC calls you

		// housekeeping -------------------------------------------------------
		void Prune(double now);  // drops forgotten minor deeds (their axes stay in the totals)
		void Reset();
		std::vector<std::uint8_t> Save() const;
		bool Load(const std::vector<std::uint8_t>& buf, std::string& err);
		static constexpr std::uint32_t kSaveVersion = 1;

	private:
		bool  EvalCond(const Condition& c, const GameQuery& q, const QuestDef& self) const;
		void  Count(const std::string& stat, double now, int add = 1);
		void  CountKillStats(const KillInfo& k, double now);
		bool  CapReached(const std::string& key, double now, int cap);
		void  GainFame(const Deed& d);
		Level LevelFrom(float pos, float neg, float fam, float fear) const;
	};

	std::uint64_t Mix(std::uint64_t x);  // splitmix64
	std::string   Lower(std::string s);
}

