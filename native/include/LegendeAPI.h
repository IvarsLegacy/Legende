#pragma once
// Legende - interface for other SKSE plugins (Heartbound/Herzensband).
// Header-only, no link dependency: send an SKSE message to "LegendeCore". If Legende is not installed nothing happens.
//
//   LegendeAPI::GiveDrink msg{ giverFormID, receiverFormID, drinkBaseFormID };   // drink 0 = "a drink" without an item
//   SKSE::GetMessagingInterface()->Dispatch(LegendeAPI::kGiveDrink, &msg, sizeof(msg), LegendeAPI::kPluginName);
//
// Heartbound owns the whole alcohol system (levels, effects, animations). Legende only records the deed "drink_given"
// when the giver is the player (reputation, nickname "Spendierhose"); it changes nothing on any actor.
// Papyrus alternative: LGD_Core.GiveDrink(Actor giver, Actor receiver, Form drink) (same meaning; returns Heartbound's level of the receiver)
//                      LGD_Core.GetDrunkLevel(Actor) -> Int 0..3 read from Heartbound,  LGD_Core.IsAlcohol(Form) -> Bool
#include <cstdint>

namespace LegendeAPI
{
	inline constexpr const char*   kPluginName = "LegendeCore";
	inline constexpr std::uint32_t kGiveDrink = 0x4C474444;  // 'LGDD'

	// Relationship stories (Heartbound reads them, Legende 1.0.0+). GetProcAddress(GetModuleHandleA("LegendeCore.dll"), ...):
	//   int32  Legende_GetHeardStories(uint32 npc, Story* out, int32 max)      stories this NPC has seen or heard, strongest first
	//   uint32 Legende_RecordActAbout(const char* act, float amount, uint32 about)  like Legende_RecordAct, remembers whom it concerns
	//   bool   Legende_GetRelationshipMod2(uint32 npc, float* out, int32 count)  out[0..5] as Legende_GetRelationshipMod, out[6] friendliness
	// acts Heartbound may send: partner_mistreated, heart_broken, devoted_partner, friend_betrayed, partner_neglected, affair_married
	//   (HB_FriendChanged is read by Legende itself; "ended" with num >= 2 becomes heart_broken there)
	// stories reported: marriage, divorce_or_breakup, affair_discovered, affair_married, infidelity, public_indecency, partner_mistreated,
	//   heart_broken, devoted_partner, best_friend, friend_praise, friendship_ended, friend_betrayed, partner_neglected
	// the struct is frozen (44 bytes): a change needs a new export name
	struct Story
	{
		std::uint32_t deedId = 0;      // stable per story: apply it once per NPC
		char          act[24] = {};    // deed key, see above
		float         strength = 0;    // 0..1 how firmly this NPC believes it (hearsay: spread in her hold x age; seen: age only)
		float         day = 0;         // GameDaysPassed when it happened
		std::uint32_t about = 0;       // FormID of the person it concerns (betrayed partner, mistreated friend), 0 = nobody in particular
		std::uint8_t  witnessed = 0;   // 1 = she saw it herself
		std::uint8_t  pad[3] = {};
	};
	static_assert(sizeof(Story) == 44);

	// ------------------------------------------------------------------ Realmforge (Legende 1.3.1+)
	// Deeds in a hold, standing per hold. GetProcAddress(GetModuleHandleA("LegendeCore.dll"), ...):
	//   uint32 Legende_RecordActIn(const char* act, float amount, int32 hold, uint32 about)  hold -1 = where the player is
	//   void   Legende_SetRuler(int32 hold, uint32 rulerKind, uint32 jarl)                  who rules a hold (use this, see below)
	//   float  Legende_GetStanding(int32 hold)                                                same scale as LGD_Core.GetStanding
	// hold: 0 WR 1 FK 2 RE 3 HA 4 HJ 5 PA 6 WI 7 EM 8 RI 9 SO. Unknown acts are ignored (return 0).
	// acts: realm_founded, city_conquered, city_negotiated, became_jarl, city_plundered, prisoner_executed, prisoner_pardoned,
	//   taxes_raised, taxes_lowered (only when the player changes them; amount = the new level)
	// Papyrus: Int LGD_Core.RecordActIn(String act, Float amount, Int hold)
	// Who rules a hold: call Legende_SetRuler (or, from a plugin that loads before LegendeCore, send RulerChanged) when it changes and once after every kPostLoadGame for each hold that is not vanilla
	// (Legende does not save it). In holds the player rules Legende skips its "Jarl's contract", people greet "my Jarl"
	// (remarks, GetAddress), the guards salute and the book shows "you are Jarl here".
	inline constexpr std::uint32_t kRulerChanged = 0x4C475252;  // 'LGRR'
	struct RulerChanged
	{
		std::int32_t  hold = -1;      // 0..9 as above
		std::uint32_t rulerKind = 0;  // 0 vanilla, 1 player, 2 Empire, 3 Stormcloaks
		std::uint32_t jarl = 0;       // FormID of the Jarl, 0 = unknown
	};
	static_assert(sizeof(RulerChanged) == 12);

	struct GiveDrink
	{
		std::uint32_t giver = 0;     // FormID of the actor who gives (player = 0x14)
		std::uint32_t receiver = 0;  // FormID of the actor who drinks
		std::uint32_t drink = 0;     // base FormID of the drink (ALCH), 0 = unspecified drink
	};
}
