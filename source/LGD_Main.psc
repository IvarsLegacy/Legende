Scriptname LGD_Main extends Quest
{Legende - main quest script: checks that LegendeCore.dll is present, re-registers the events after loading and
hands the engine statistics without a native event (Game.QueryStat) to the DLL for Skyrim Reputation's rules.}

Event OnInit()
	CheckDll()
	RegisterForModEvent("LGD_PullStats", "OnPullStats")
	RegisterForModEvent("LGD_SpouseBetrayed", "OnSpouseBetrayed")
	SeedStats()
	PushStats()
EndEvent

Function CheckDll()
	If LGD_Core.GetVersion() < 1
		Debug.Notification("Legende: LegendeCore.dll is missing.")
	EndIf
EndFunction

; called by the player alias after every load (see LGD_PlayerAlias)
Function OnGameLoaded()
	CheckDll()
	LGD_React r = Game.GetFormFromFile(0x811, "Legende.esp") as LGD_React
	If r
		r.RegisterEvents()
	EndIf
	RegisterForModEvent("LGD_PullStats", "OnPullStats")
	RegisterForModEvent("LGD_SpouseBetrayed", "OnSpouseBetrayed")
	SeedStats()
	PushStats()
EndFunction

; Hands Game.QueryStat values to the DLL: only the engine statistics that have no native event (all rules are in the DLL).
Function PushStats()
	String[] n = new String[18]
	n[0] = "Persuasions"
	n[1] = "Intimidations"
	n[2] = "Bribes"
	n[3] = "Days Jailed"
	n[4] = "Trespasses"
	n[5] = "Jail Escapes"
	n[6] = "Stores Invested In"
	n[7] = "Houses Owned"
	n[8] = "Brawls Won"
	n[9] = "Fines Paid"
	n[10] = "Misc Objectives Completed"
	n[11] = "Murders"
	n[12] = "Items Stolen"
	n[13] = "Horses Stolen"
	n[14] = "Pockets Picked"
	n[15] = "Necks Bitten"
	n[16] = "Mauls"
	n[17] = "Werewolf Transformations"
	LGD_Core.SetQueryStats(n, Query(n), false)
EndFunction

; once per load: starting values for the statistics the DLL counts from game events (used only the first time per save)
Function SeedStats()
	String[] n = new String[13]
	n[0] = "Quests Completed"
	n[1] = "Thieves' Guild Quests Completed"
	n[2] = "The Dark Brotherhood Quests Completed"
	n[3] = "The Companions Quests Completed"
	n[4] = "College of Winterhold Quests Completed"
	n[5] = "Civil War Quests Completed"
	n[6] = "Locations Discovered"
	n[7] = "Dungeons Cleared"
	n[8] = "People Killed"
	n[9] = "Undead Killed"
	n[10] = "Daedra Killed"
	n[11] = "Books Read"
	n[12] = "Souls Trapped"
	LGD_Core.SetQueryStats(n, Query(n), true)
EndFunction

Int[] Function Query(String[] names)
	Int[] v = Utility.CreateIntArray(names.Length)
	Int i = 0
	While i < names.Length
		v[i] = Game.QueryStat(names[i])
		i += 1
	EndWhile
	Return v
EndFunction

; called by LegendeCore.dll (Letters.cpp): the vanilla courier brings the letter, like Skyrim Reputation's courier fragments
Function SendLetter(Form akLetter) Global
	WICourierScript courier = Game.GetFormFromFile(0x039F82, "Skyrim.esm") as WICourierScript
	If courier && akLetter
		courier.AddItemToContainer(akLetter)
	EndIf
EndFunction

; called by LegendeCore.dll (Contracts.cpp): the courier brings a contract letter, and the pay with it
Function SendPayment(Form akLetter, Int aiGold) Global
	WICourierScript courier = Game.GetFormFromFile(0x039F82, "Skyrim.esm") as WICourierScript
	If courier && akLetter
		courier.AddItemToContainer(akLetter)
		If aiGold > 0
			courier.AddItemToContainer(Game.GetFormFromFile(0x00000F, "Skyrim.esm"), aiGold)
		EndIf
	EndIf
EndFunction

; called by LegendeCore.dll (Suspicion.cpp): Dawnguard / Vigilants of Stendarr turn hostile like in Skyrim Reputation
Function SetPlayerEnemy(Faction akFaction, Bool abEnemy) Global
	If akFaction
		akFaction.SetPlayerEnemy(abEnemy)
	EndIf
EndFunction

Event OnPullStats(String eventName, String strArg, Float numArg, Form sender)
	PushStats()
EndEvent

; OStim / SexLab (Intimacy.cpp): the spouse of the player's lover saw it. Relationship rank to rival (-1): bitter, not hostile.
Event OnSpouseBetrayed(String eventName, String strArg, Float numArg, Form sender)
	Actor spouse = sender as Actor
	Actor player = Game.GetPlayer()
	If spouse && !spouse.IsDead() && spouse.GetRelationshipRank(player) > -1
		spouse.SetRelationshipRank(player, -1)
	EndIf
EndEvent

; called by LegendeCore.dll (Forsworn.cpp): Skyrim Reputation's Forsworn reactions (SR_ForswornAllegianceCheck_Scr)
; aiMode 1 = allies (SetForswornAllyReactions), 0 = enemies (SetForswornEnemyReactions), -1 = back to vanilla (ResetFactionReactions)
Function SetForswornRelations(Int aiMode) Global
	Faction forsworn = Game.GetFormFromFile(0x043599, "Skyrim.esm") as Faction
	Faction dogs = Game.GetFormFromFile(0x0E0CD8, "Skyrim.esm") as Faction
	Faction druadach = Game.GetFormFromFile(0x0E3609, "Skyrim.esm") as Faction
	Faction player = Game.GetFormFromFile(0x000DB1, "Skyrim.esm") as Faction
	Faction horse = Game.GetFormFromFile(0x068D78, "Skyrim.esm") as Faction
	Faction follower = Game.GetFormFromFile(0x05C84E, "Skyrim.esm") as Faction
	Faction hireling = Game.GetFormFromFile(0x0BD738, "Skyrim.esm") as Faction
	If aiMode == 1
		forsworn.SetPlayerEnemy(false)
		forsworn.SetAlly(player)
		forsworn.SetAlly(horse, true, true)
		forsworn.SetAlly(follower, true, true)
		forsworn.SetAlly(hireling, true, true)
		dogs.SetPlayerEnemy(false)
		dogs.SetAlly(horse, true, true)
		dogs.SetAlly(follower, true, true)
		dogs.SetAlly(hireling, true, true)
		druadach.SetPlayerEnemy(false)
		druadach.SetAlly(player)
		druadach.SetAlly(horse, true, true)
		druadach.SetAlly(follower, true, true)
		druadach.SetAlly(hireling, true, true)
	ElseIf aiMode == 0
		forsworn.SetPlayerEnemy()
		forsworn.SetEnemy(player)
		forsworn.SetEnemy(horse)
		forsworn.SetEnemy(follower)
		forsworn.SetEnemy(hireling)
		dogs.SetPlayerEnemy()
		dogs.SetEnemy(horse)
		dogs.SetEnemy(follower)
		dogs.SetEnemy(hireling)
		druadach.SetPlayerEnemy()
		druadach.SetEnemy(player)
		druadach.SetEnemy(horse)
		druadach.SetEnemy(follower)
		druadach.SetEnemy(hireling)
	Else
		forsworn.SetPlayerEnemy()
		forsworn.SetEnemy(player, true, true)
		forsworn.SetEnemy(horse, true, true)
		forsworn.SetEnemy(follower, true, true)
		forsworn.SetEnemy(hireling, true, true)
		dogs.SetPlayerEnemy()
		dogs.SetEnemy(horse, true, true)
		dogs.SetEnemy(follower, true, true)
		dogs.SetEnemy(hireling, true, true)
		Quest ms02 = Game.GetFormFromFile(0x040A5E, "Skyrim.esm") as Quest
		If ms02.IsStageDone(100)
			druadach.SetPlayerEnemy(false)
			druadach.SetAlly(player)
		Else
			druadach.SetPlayerEnemy()
			druadach.SetEnemy(player, true, true)
		EndIf
		druadach.SetEnemy(horse, true, true)
		druadach.SetEnemy(follower, true, true)
		druadach.SetEnemy(hireling, true, true)
	EndIf
EndFunction

; called by LegendeCore.dll (Letters.cpp): what Skyrim Reputation's letter scripts do when a letter is read or received
Function LetterEffect(String asKind, Int aiAmount, Form akForm) Global
	Actor pc = Game.GetPlayer()
	Faction reach = Game.GetFormFromFile(0x02816C, "Skyrim.esm") as Faction
	If asKind == "gold_large"          ; SR_Note_OnRead_AddGoldReward_Lrg
		pc.AddItem(Game.GetFormFromFile(0x0C0405, "Skyrim.esm"))
	ElseIf asKind == "gold_medium"     ; SR_Note_OnRead_AddGoldReward_Med
		pc.AddItem(Game.GetFormFromFile(0x0C0404, "Skyrim.esm"))
	ElseIf asKind == "bounty_reach"    ; SR_Note_OnRead_AddBountyReach
		reach.SetCrimeGoldViolent(aiAmount)
		Note("There is a bounty of {} septims on your head in the Reach.", aiAmount)
	ElseIf asKind == "bounty_reach_clear"  ; SR_Note_OnRead_ClearBountyReach
		reach.SetCrimeGold(0)         ; both kinds: the betrayal letter's bounty is a violent one
		reach.SetCrimeGoldViolent(0)
		Note("Your bounty in the Reach has been lifted.")
	ElseIf asKind == "curse"           ; SR_Note_AddSpellOnRead_Scr: the hagravens' letter curses its reader
		(Game.GetFormFromFile(0x023BB6, "Skyrim.esm") as Sound).Play(pc)
		Utility.Wait(1.0)
		Note("The letter was cursed!")
		pc.PlayIdle(Game.GetFormFromFile(0x10E812, "Skyrim.esm") as Idle)
		pc.AddSpell(Game.GetFormFromFile(0x0B8782, "Skyrim.esm") as Spell, false)
		pc.AddSpell(Game.GetFormFromFile(0x0B877F, "Skyrim.esm") as Spell, false)
	ElseIf asKind == "start"           ; start a quest (Companions suspension, College / Thieves Guild rejoin quests)
		Quest q = akForm as Quest
		If q && !q.IsRunning()
			q.Start()
		EndIf
	ElseIf asKind == "stage"           ; set a stage if the quest is running and below it
		Quest q = akForm as Quest
		If q && q.IsRunning() && q.GetStage() < aiAmount
			q.SetStage(aiAmount)
		EndIf
	EndIf
EndFunction

; 1.3.0: translated notification (falls back to English without LegendeCore.dll)
Function Note(String asText, String asArg = "") Global
	String t = LGD_Core.Translate(asText, asArg)
	If t == ""
		t = asText
		Int i = StringUtil.Find(t, "{}")
		If i >= 0
			t = StringUtil.Substring(t, 0, i) + asArg + StringUtil.Substring(t, i + 2)
		EndIf
	EndIf
	Debug.Notification(t)
EndFunction
