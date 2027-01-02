// Legende - SKSE plugin side (game adapter around the engine-independent core in ../core)
#pragma once

#include <format>
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <spdlog/spdlog.h>

#include "Legende/Legende.h"

#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace LGD
{
	constexpr int kVersion = 1;
	constexpr const char* kEsp = "Legende.esp";
	// a plugin that is active in this game (full or light). LookupModByName also finds plugins that are only in Data, switched off.
	inline bool PluginLoaded(RE::TESDataHandler* dh, std::string_view name)
	{
		return dh && (dh->LookupLoadedModByName(name) || dh->LookupLoadedLightModByName(name));
	}

	std::recursive_mutex& Lock();
	Legende::Core&        Engine();
	double                Now();  // GameDaysPassed

	// forms.json lookups (editor id -> form), resolved after kDataLoaded
	RE::TESForm* Form(const std::string& editorId);
	template <class T> T* FormAs(const std::string& e) { auto f = Form(e); return f ? f->As<T>() : nullptr; }

	// game adapter
	Legende::Hold     HoldOf(const RE::BGSLocation* loc);
	Legende::Hold     HoldOfRef(const RE::TESObjectREFR* r);
	Legende::Listener ListenerOf(RE::Actor* a);
	Legende::Appearance PlayerAppearance();
	Legende::PersonalRelation PersonalOf(RE::Actor* a);  // from Heartbound via SetPersonal (exported), else vanilla rank
	bool FormerLover(RE::FormID id);        // 1.3.3: had an OStim/SexLab scene with the player (stat intim_partner:<id>)
	std::vector<std::uint32_t> Witnesses(RE::TESObjectREFR* around, float radius = 2500.0f);
	void FeedingSeen();                     // 1.2.2: "Necks Bitten" rose (stat pull)
	void NoteActivatedActor(RE::Actor* a);
	// 1.2.3 (Nexus via Heartbound 26.12., "the friend started pulling away and doing the Legende wave" during a hug):
	// someone another mod holds in place - OStim locks scene actors with SetRestrained + SetDontMove, Heartbound holds
	// 1.3.0 (Nexus crash log, 1.6.640): CommonLib's Actor::GetGoldAmount dereferences the default object "Gold" without a
	// check and crashed when a mod's DefaultObjectManager override left it empty. Count the gold form (0xF) directly.
	inline int ActorGold(RE::Actor* a)
	{
		if (!a) return 0;
		static auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
		if (!gold) return 0;
		const auto n = a->GetInventoryCounts([](RE::TESBoundObject& o) { return o.GetFormID() == 0xF; }, true);
		const auto it = n.find(gold);
		return it != n.end() ? static_cast<int>(it->second) : 0;
	}

	// talk partners with SetDontMove - gets no gesture and no reaction from Legende.
	// 1.3.0: the town herald (LegendeWelt.esp 0x8A0, placed by Herald.cpp)
	inline bool IsHerald(RE::Actor* a)
	{
		static RE::TESForm* herald = RE::TESDataHandler::GetSingleton()->LookupForm(0x8A0, "LegendeWelt.esp");
		auto base = a ? a->GetActorBase() : nullptr;
		return herald && base && (base == herald || a->GetTemplateActorBase() == herald);
	}
	inline bool HeldInPlace(RE::Actor* a)
	{
		if (!a) return false;
		// OStim: "actors will only be in these factions during scenes" (OStim\list of API forms.txt, OStimActorCountFaction)
		static RE::TESFaction* inScene = [] {
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESFaction>(0xECA, "OStim.esp") : nullptr;
		}();
		if (inScene && a->IsInFaction(inScene)) return true;
		// Papyrus SetRestrained sets the life state to kRestrained (6); SetDontMove showed up in game as life state 9
		// (actor dump 26.12.). Anything but "alive" (restrained, unconscious, bleedout, essential down ...) gets no gesture.
		auto st = a->AsActorState();
		return st && st->GetLifeState() != RE::ACTOR_LIFE_STATE::kAlive;
	}  // 1.2.2: the player activated a person (Events.cpp): witnesses of that moment
	Legende::GameQuery GameQuery();

	// quest stage memory (events seen this playthrough, saved with the core)
	void NoteStage(RE::FormID quest, std::uint16_t stage);
	bool StageSeen(RE::FormID quest, std::uint16_t stage);

	// modules
	void LoadSettings();
	void LoadData();
	void RegisterEvents();
	void StartTicker();
	void SweepQuests(bool retro);
	void UpdateNearbyNPCs(const std::vector<RE::FormID>* only = nullptr);  // nullptr: everyone near the player
	bool ReactionsRunning();
	void TickReactions();
	bool LoadedRecently(RE::FormID id);  // Events.cpp: 3D loaded less than 5 s ago (no reactions yet)
	void EndAllReactions();  // loading screen / wait menu opens: reactions end, aliases cleared
	void DebugStartReaction(RE::Actor* a, Legende::Behavior b);  // test: the same start as a real reaction (alias, package, gestures)
	void WakeTicker();  // Events.cpp: the short timer runs again (a reaction was started from outside the update)
	void InvalidateListener(RE::FormID id);
	void RequestUpdate(unsigned what);
	void SettleAfterLoad();  // Events.cpp: 5 s without any Legende work after a save is loaded / a new game
	void FixNecromancyDeeds();  // Events.cpp, 1.3.4: old "seen raising the dead" entries, once per save
	void DebugMissive(RE::TESQuest* q, bool done);  // test entry: a Missives job finished / failed
	void RequestActor(RE::FormID id);  // judge this one actor on the next frame  // Events.cpp: queue work for the next frame (bits below)
	namespace Upd { enum : unsigned { kNearby = 1, kEffects = 2, kSuspicion = 4, kHerald = 8, kForsworn = 16, kHouse = 32, kStats = 64, kLook = 128, kCrime = 256, kQuests = 512, kAll = 1023 }; }
	void MirrorGreetingGlobals(RE::PlayerCharacter* pc);  // LegendeStimmen.esp state globals
	extern bool g_ignoreDeaths;  // Legende.ini [Debug] IgnoreDeaths: skip every death (crash hunting)
	void Notify(const std::string& text);
	// Translate.cpp: Legende/translation.json (external translations, always first) and the optional Polyglot In-Game
	// Translation Framework (Polyglot, PolyglotAPI.h)
	void LoadTranslation();              // plugin load: translation.json
	void ConnectTranslationFramework();  // kPostLoad: register with the framework if it is installed
	bool HasTranslation();
	const char* Tr(const char* s);
	std::string Tr(const std::string& s);
	// a translated format (placeholders checked at load): std::vformat, the same in the SE/AE and the 1.7 build
	template <class... A>
	std::string TrF(const char* key, const A&... a) { return std::vformat(Tr(key), std::make_format_args(a...)); }
	void SendEvent(const char* name, float num, RE::TESForm* sender);  // SKSE mod event to Papyrus
	bool RegisterPapyrus(RE::BSScript::IVirtualMachine* vm);

	// gestures, faces and small passing reactions (Gestures.cpp, data/gestures.json)
	namespace Gestures
	{
		void        Load(const std::string& dataFolder);
		void        Start(RE::Actor* a, Legende::Behavior b, const Legende::Listener& l, float distToPlayer, bool stay = false);  // stay: gesture where they are
		void        Stop(RE::Actor* a);
		void        NoteLoadCell();  // first update after loading: gestures stay off until the player leaves this cell
		void        Repeat(RE::Actor* a, const Legende::Listener& l, float distToPlayer);
		bool        Finished(RE::Actor* a);  // the reaction scene is over (hold / max / player gone)
		void        Passing(RE::Actor* a, Legende::Level level, const Legende::Listener& l, float distToPlayer);
		const char* LevelKey(Legende::Level l);
		void        Forget(RE::FormID id);
		void        Clear();
	}
	namespace Remarks  // unvoiced remarks as a HUD subtitle line (Remarks.cpp, data/remarks.json)
	{
		void Load(const std::string& dataFolder);
		void Show(const std::string& speaker, const std::string& text, bool whisper);
		void React(RE::Actor* a, Legende::Behavior b, const Legende::Judgement& j, const Legende::Listener& l, float dist);
		void Passing(RE::Actor* a, const Legende::Judgement& j, const Legende::Listener& l, float dist);
		void Force();  // test: the next React / Passing speaks regardless of chance and rate limits
		void DebugSay(RE::Actor* a, float dist = 150.0f, bool whisper = false);  // test: a "Liked" passing line in this person's voice, now, as if at dist
		int  DebugDragon(const std::string& what, RE::Actor* a);  // test (1.3.4): worn title said / title greeting / dragon lines among 300 everyday picks
		void Clear();
	}
	bool IsThaneOf(Legende::Hold h);
	void LogThanes();
	void SaveModuleSetting(const std::string& key, bool on);  // [Modules] in Legende.ini
	void SaveRemarkVolume(float v);  // Legende.ini [Tuning] RemarkVolume (percent)
	void SaveRacism(float v);  // Legende.ini [Tuning] RacePrejudice

	// vampire / werewolf suspicion, Skyrim Reputation rules (Suspicion.cpp)
	struct SuspicionT { int vampire = 0, werewolf = 0, werewolfStage = 0; };
	const SuspicionT& Verdacht();
	// dark stories in a hold: Legende's dark deeds plus the vampire / werewolf whispers (from suspicion 3 / 9), strongest first
	std::vector<Legende::DarkRumour> AllDarkRumours(Legende::Hold h, double now);
	void              SetBeastStats(int necks, int mauls, int wwTransforms);
	void              NoteTransformationSeen();
	bool              PlayerInBeastForm();
	void              UpdateSuspicion();
	void              ResetSuspicionRuntime();

	namespace UI
	{
		void        RegisterPages();
		const char* HoldLabel(Legende::Hold h);
		const char* LevelLabel(Legende::Level l);
		std::string DeedLabel(const Legende::Core& c, const Legende::Deed& d);
		std::string TitleName(const std::string& name);  // "Lord / Lady" -> the half for the player's sex
	}
	// Prisma book of the legend (Prisma.cpp, view/Legende/menu.html)
	namespace Book
	{
		void Init();                                   // after data loaded (Prisma UI may be missing)
		int GivePower(const char* why = "game load");   // on load / new game, race switch, race menu, loading screens, menu button; 1 given, 0 had it, -1 failed
		void Open(const std::string& tab = "overview");
		void OpenEstate(const std::string& propertyId); // sign activated
		bool IsOpen();
		void Redraw();                                 // draws the open book again (language switch)
		void Debug(const std::string& cmd);           // tests: open:<tab> estate:<id> cmd:<lgSend> pad:<act> close dump
	}
	// drunkenness (Drunk.cpp)
	namespace Drunk { void Init(); void OnLoad(); void Tick(); void OnEffectApplied(RE::FormID mgef); int PlayerLevel(); int Level(RE::Actor* a); bool IsAlcohol(RE::FormID drink);
		int GiveDrink(RE::Actor* giver, RE::Actor* receiver, RE::FormID drink); }
	// property (Estates.cpp): Real Estate rebuilt natively
	struct RefSpec { std::string plugin; RE::FormID id = 0; };
	struct Property
	{
		std::string id, name, nameDe, type, city;
		Legende::Hold hold = Legende::Hold::None;
		int price = 0, sellPrice = 0, incomeWeek = 0, upkeepWeek = 0;  // upkeep: miners' wages (Real Estate charges them every period)
		RE::FormID sign = 0;
		RefSpec marker, reDeed, reRent;
		RefSpec location;  // 1.3.4: mines with enemies are sold only once this location is cleared (as in Real Estate)
		std::vector<RefSpec> mineEnemies;
	};
	// ShadowMask (only when ShadowMask.dll is loaded): mask and faction disguises (ShadowMask.cpp)
	namespace ShadowMask
	{
		bool        Loaded();
		bool        Masked();
		bool        Disguised();
		std::string DisguiseName();
		void        Refresh();  // reads ShadowMask's status file when it changed
	}
	// contracts from the Jarl and the guilds, by courier (Contracts.cpp; 1.2)
	namespace Contracts
	{
		void  On(int kind, Legende::Hold where, int n);  // kind 0 clear, 1 dragon, 2 supply crates, 3 expand
		void  Tick();
		void  DebugOffer(int issuer);
		float CharterBonus(Legende::Hold h);
	}
	namespace Estates
	{
		int  OwnedIn(Legende::Hold h);  // Hold::All: everywhere
		void Load(const std::string& dataFolder);
		void Tick();
		void OnLoad();
		bool RealEstateLoaded();
		const std::vector<Property>& All();
		const Property* BySign(RE::TESObjectREFR* ref);
		int  Level(const Property& p);              // 0 not owned, else rent level + 1
		int  IncomeWeek(const Property& p);
		int  IncomeWeek(const Property& p, int level);
		int  GoldWaiting();
		int  UpkeepWeek();                          // wages of all owned mines per 7 days
		void RecountOwned();                        // after ModLinks counted a house bought in another mod
		void DebugRemigrate();                      // test entry: take Real Estate's safe over again
		std::string Buy(const std::string& id, int rentLevel);
		void OnEnemyDeath(RE::FormID dead);         // 1.3.4: a mine with enemies is for sale once they are all dead
		std::string Sell(const std::string& id);
		std::string SetRent(const std::string& id, int rentLevel);
		int  Collect();
		// 1.1 economy (Legende/Econ.h, after Tamriel Estates): tiers, guards, raids, trade events, crates
		int  Tier(const Property& p);               // 1..4
		int  Guard(const Property& p);              // 0..3
		int  WeekNow(const Property& p);            // this week's expected income with every modifier
		int  WagesWeek(const Property& p);          // upkeep x tier + guard wages
		float RaidChanceNow(const Property& p);     // per day
		int  DamagedDays(const Property& p);        // raided: earns half for this many more days
		int  Crates(const Property& p);             // supply crates waiting
		int  CratesAll();
		float HoldBonus(Legende::Hold h);          // synergy + cleared dungeons + dragon boom
		int  Bounty(Legende::Hold h);
		std::string Upgrade(const std::string& id);
		std::string HireGuard(const std::string& id);
		std::string ClaimCrates();
		void OnDragonSlain(Legende::Hold h);
		void OnCleared(Legende::Hold h);
		bool TamrielEstatesLoaded();
		// switches for city overhauls (Legende.ini [Property]): whole system and single towns ("Countryside" = outside the towns)
		const std::vector<std::string>& Towns();
		bool PropertyOn();
		bool TownEnabled(const std::string& town);
		bool TownOn(const Property& p);
		void SetPropertyOn(bool on);
		void SetTown(const std::string& town, bool on);
		void RefreshSigns();
	}
	void ApplyEffects();
	namespace Letters { void Load(const std::string& dataFolder); void Tick(); void Init(); }
	// Skyrim Reputation's Forsworn allegiance (Forsworn.cpp)
	namespace Forsworn { void Tick(); void OnLoad(); bool Active(); void SetTempEnemy(const char* why); void LetterReceived();
		void OnPlayerAttacked(RE::Actor* victim, bool killed); }
	// other mods' quests / items that count for Legende (ModLinks.cpp, data/modlinks.json)
	namespace ModLinks { void Load(const std::string& dataFolder); void Tick(); std::vector<std::string> Plugins(); void OnTopic(RE::FormID info, RE::TESObjectREFR* speaker); }
	// links to other mods (Integrations.cpp): each works only with its mod loaded AND switched on (Legende.ini [Integrations])
	namespace Integr
	{
		struct Def { std::string id, name, plugin, what; };
		void Init();                                   // after LoadData
		const std::vector<Def>& All();
		bool Present(const Def& d);                    // its mod is loaded
		bool Enabled(const std::string& id);           // the player's switch
		bool On(const std::string& id);                // loaded and switched on
		bool PluginOn(const std::string& plugin);      // vanilla / Legende always; other mods: loaded and switched on
		void Set(const std::string& id, bool on);
	}
	// optional OStim / SexLab: love scenes with the player (Intimacy.cpp)
	namespace Intimacy { void Init(); }
	namespace Guild { void Init(); bool StampDiscount(); void FollowStamp(); }  // 1.3.3 Adventurers Guild: ranks, crest stamps, leader board become stories
	namespace Isekai  // 1.3.4 Isekai Hero (IsekaiHero.cpp): the System's gift is not fame, its ranks are stories, renown pays System Points
	{
		void Init(); void OnMessage(const SKSE::MessagingInterface::Message* m); void ResetTransient();
		int OwnSkill(const Legende::Core& c, std::size_t i, int raw); void SeeSkills(const std::array<int, 12>& raw);
		void PayRenown(Legende::Core& c, double now); int Debug(const std::string& what, int a, int b);
	}
	namespace Afdi { void Init(); }  // 1.3.1 Aetherium Forge Destroys Items: artifacts destroyed in the forge are deeds
	namespace Herald { void Load(const std::string& dataFolder); void Tick(); bool Near(); int Buy(int index); int DebugHeadlineIsDragon(); }

	// ETHOS takeover (Ethos.cpp, Menu.cpp). Legende.esp keeps ETHOS's records at ETHOS id + 0x40.
	namespace Ethos
	{
		constexpr RE::FormID kGStatistics = 0x841, kGSystem = 0x842, kGGoodColor = 0x843, kGEvilColor = 0x844, kGOverlay = 0x845,
		                     kGRewards = 0x846, kFOutcast = 0x848;
		struct GameStatsT { std::int32_t itemsStolen = 0, horsesStolen = 0, pocketsPicked = 0, murders = 0; bool known = false; };

		void        Init();         // kDataLoaded: rules, textures, theft monitor, menu page
		void        OnGameStart();  // after loading / new game
		void        Tick(std::uint64_t tick);
		void        SyncSettings(); // MCM globals -> core settings (call with Lock held)
		float       IniRulePoints(RE::Actor* victim);
		void        AfterKill(bool guard, float moralDelta);  // gold rewards
		void        ApplyLook();
		void        SetMoral(float v);  // debug: set the shown moral value
		GameStatsT& GameStats();        // Game.QueryStat values from Papyrus
		std::string OverlayTexture(const std::string& region, bool good);
		bool        IsOverlayTexture(const std::string& tex);
		void        RegisterMenu();     // SKSE Menu Framework page (optional)
	}

	// serialization
	void OnSave(SKSE::SerializationInterface* s);
	void OnLoad(SKSE::SerializationInterface* s);
	void OnRevert(SKSE::SerializationInterface* s);

	// Heartbound bridge: personal relations pushed by Heartbound (or anything else) through the exported C API
	struct Personal { float aff = 0, trust = 0, hours = 0; int stage = 0; };
	std::unordered_map<RE::FormID, Personal>& PersonalCache();

	// Realmforge bridge (LegendeAPI.h kRulerChanged): who rules each hold. Not saved: Realmforge sends it again after every load.
	namespace Realm
	{
		void SetRuler(std::int32_t hold, std::uint32_t kind, std::uint32_t jarl);
		bool PlayerRules(Legende::Hold h);
		void Clear();
	}
}
