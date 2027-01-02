Scriptname LGD_Core Hidden
{Legende - native functions of LegendeCore.dll}

Int Function GetVersion() Global Native
Float Function GetMoral() Global Native
; 1.3.0: a text through the translation table (shared translation system); "{}" in it is replaced by asArg
String Function Translate(String asText, String asArg = "") Global Native
Float Function GetFame() Global Native
Bool Function IsOutcast() Global Native
Int Function GetOverlayPhase() Global Native
; hold: -1 = where the player is, else 0 WR 1 FK 2 RE 3 HA 4 HJ 5 PA 6 WI 7 EM 8 RI 9 SO
Float Function GetStanding(Int hold) Global Native
; aedric daedric law crime dependability ambition ethos
Float Function GetAxis(String name) Global Native
; 0 Unknown 1 Newcomer 2 Neutral 3 Disliked 4 Liked 5 Hated 6 Admired 7 Feared 8 Worshipped
Int Function GetLevel(Actor npc) Global Native
Float Function GetOpinion(Actor npc) Global Native
String Function GetAddress(Actor npc) Global Native
String Function GetHeadline(Actor npc) Global Native
; charm attraction initiative firstaff firsttrust weight
Float Function GetRelationshipMod(Actor npc, String key) Global Native
String Function GetTitle() Global Native
String[] Function GetUnlockedTitles() Global Native
Bool Function SetTitle(String id) Global Native
Int Function BuyTitle(String id, Int gold) Global Native
Int Function RecordAct(String id, Float amount) Global Native
; a deed in a given hold (-1 = where the player is, 0 WR .. 9 SO); for Realmforge and other mods
Int Function RecordActIn(String id, Float amount, Int hold) Global Native
Function SetWarSide(String war, String side) Global Native
Int Function GetBehavior(Actor npc) Global Native
Function Refresh() Global Native
String[] Function GetChronicle(Int max) Global Native

; ---- ETHOS (taken over from ETHOS_Statistics, 1.2.0)
; statistics: 0 TotalKills 1 TheftsCommitted 2 Bandits 3 Forsworn 4 Vampires 5 Warlocks 6 Necromancers 7 Guards 8 Civilians
; 9 Draugr 10 Skeletons 11 DragonPriests 12 Falmer 13 Chaurus 14 Spiders 15 Trolls 16 Giants 17 SabreCats 18 IceWraiths
; 19 Spriggans 20 Hagravens 21 Dremora 22 Atronachs 23 Dragons 24 Werewolves 25 Animals 26 ChickensRabbits 27 Dogs 28 Foxes
; 29 Deer 30 Goats 31 Cows 32 Horses
Int Function GetStat(Int statID) Global Native
Int Function GetTotalKills() Global Native
; any Legende counter, e.g. "thefts", "items_stolen", "murders"
Int Function GetCounter(String key) Global Native
Function ResetStats() Global Native
; per-region overlay textures (Overlays.ini / good_face.dds ... / symbol.dds, vains.dds)
String Function GetOverlayTexture(String region, Bool good) Global Native
Bool Function IsOverlayTexture(String tex) Global Native
; Game.QueryStat values for Skyrim Reputation's crime rules (sent by LGD_Main every 30 s)
Function SetGameStats(Int itemsStolen, Int horsesStolen, Int pocketsPicked, Int murders) Global Native
Int Function BuyTitleIndex(Int index) Global Native
; drinks - the alcohol system is Heartbound's; GiveDrink only records the player's generosity (reputation). GetDrunkLevel reads Heartbound.
Int Function GiveDrink(Actor giver, Actor receiver, Form drink) Global Native
Int Function GetDrunkLevel(Actor akActor) Global Native
Bool Function IsAlcohol(Form akDrink) Global Native
Function SetBeastStats(Int necksBitten, Int mauls, Int werewolfTransformations) Global Native
; Game.QueryStat values in one batch (LGD_Main.PushStats). seed = stats the DLL counts from game events itself:
; taken once per save so older saves keep their history. The two natives above are kept for old scripts only.
Function SetQueryStats(String[] names, Int[] values, Bool seed) Global Native
; debug: set the moral value that is shown
Function SetMoral(Float value) Global Native
; Legende.ini [Modules]: Transformation, Outcast, Moral, Rewards, Statistics, Greetings, NPCBehavior, News, Standing, Titles,
; VampireWerewolf, GameEffects, FactionsLetters, Relationships, Notifications
Bool Function IsModuleOn(String name) Global Native

; Skyrim Reputation's Forsworn allegiance (Forsworn.cpp): the Forsworn turn on the player until they leave Forsworn land
Function ForswornTempEnemy() Global Native

; tests: open:<tab> estate:<id> cmd:<lgSend text> pad:<up|down|lb|rb|a|b> close dump (writes the page to LegendeCore.log)
Function DebugBook(String cmd) Global Native
Function DebugEstateMigrate() Global Native  ; test: take Real Estate's safe over again
Int Function DebugIsekai(String what, Int a, Int b) Global Native
Int Function DebugDragon(String what, Actor a) Global Native  ; test 1.3.4: Isekai Hero link with a stand-in for the mod
Function DebugNecroOld(Actor witness) Global Native  ; test 1.3.4: old-price necromancy entry, then the one-time fix
ObjectReference Function DebugAliasRef(Quest q, String aliasName) Global Native  ; test: what a quest alias points to
Function DebugMissive(Quest q, Bool done) Global Native  ; test: a Missives job finished / failed
String Function DebugLandTexture() Global Native  ; test: landscape texture under the player
Function DebugSkin(Actor akActor) Global Native  ; test: every drawn shape of the actor with its lighting shader values (log "skin shape")
Function DebugEquipNative(Actor akActor, Form akItem, Bool abEquip) Global Native  ; test: equip/unequip like outfit mods (ActorEquipManager, apply now)
Function DebugGesture(Actor akNpc, Int aiBehavior) Global Native  ; test: the NPC plays the gestures of a reaction (Behavior number)
Function DebugReact(Actor akNpc, Int aiBehavior) Global Native  ; test: start a whole reaction (alias + package + gestures)
Function DebugConditions(Actor akNpc, Form akQuestOrTopic) Global Native  ; test: log which dialogue conditions fail on an NPC
Function DebugAgeNews(Float days) Global Native  ; test: news as if it had happened some days ago
Function DebugRuler(Int hold, Int kind) Global Native  ; test: like Realmforge's RulerChanged (kind 0 vanilla, 1 player, 2 Empire, 3 Stormcloaks)
Function DebugSetCounter(String key, Int value) Global Native  ; test: set one of Legende's own counters (0 removes it)
