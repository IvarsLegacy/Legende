Scriptname LGD_React extends Quest
{Legende - puts reacting NPCs into the reactor aliases (their packages: follow, approach, applaud, flee, cower)
and turns their head to the player. LegendeCore.dll decides who reacts and how (ModEvents LGD_React / LGD_ReactEnd)
and plays gestures and faces itself (Gestures.cpp, data/gestures.json).}

; Behaviour ids (Legende.h): 1 Admire 2 FanFollow 3 ChildFollow 4 Curious 5 Whisper 6 Mock 7 Contempt 8 ThrowRotten
;                            9 Fear 10 StepAside 11 Suspicion 12 Hostile 13 Mob 14 Worry
;                            15 Bow 16 Kneel 17 Wave 18 Salute 19 Pray 20 Beg 21 Bless

Event OnInit()
	RegisterEvents()
EndEvent

Function RegisterEvents()
	RegisterForModEvent("LGD_React", "OnLGDReact")
	RegisterForModEvent("LGD_ReactEnd", "OnLGDReactEnd")
EndFunction

Event OnLGDReact(String asEvent, String asTopic, Float afBehavior, Form akSender)
	Actor npc = akSender as Actor
	If !npc || npc.IsDead()
		Return
	EndIf
	Int b = afBehavior as Int
	If b >= 100 ; 1.2.2: guards, traders, people further away - they greet you from where they stand, no package towards you
		b -= 100
		npc.SetLookAt(Game.GetPlayer(), False)
		If b == 8
			ThrowRotten(npc)
		EndIf
		Return
	EndIf
	If b == 9 ; fear (Fable): first they duck and cower, looking at you, then they get up and run (User 21.12.)
		npc.SetLookAt(Game.GetPlayer(), False)
		Utility.Wait(3.5)
		If npc.IsDead() || npc.GetFactionRank(Game.GetFormFromFile(0x801, "Legende.esp") as Faction) != 9 ; reaction ended meanwhile (loading screen, waiting)
			npc.ClearLookAt()
			Return
		EndIf
		Debug.SendAnimationEvent(npc, "IdleChairExitStart")
		npc.ClearLookAt()
	EndIf
	If npc.IsEssential() ; quest people: no package (it would walk them away from their duties) - they look at you, the DLL turns them
		npc.SetLookAt(Game.GetPlayer(), False)
		Return
	EndIf
	ReferenceAlias slot = FindSlot(npc)
	If !slot
		npc.SetLookAt(Game.GetPlayer(), False)
		Return
	EndIf
	slot.ForceRefTo(npc)
	npc.EvaluatePackage()
	If b != 9 && b != 12 && b != 13 ; fleeing / attacking NPCs look where they run
		npc.SetLookAt(Game.GetPlayer(), False)
	EndIf
	If b == 8 ; rotten vegetables (Fable): a few pieces of food fly at the player
		ThrowRotten(npc)
	EndIf
	If b == 13 ; angry mob: only when the player is an outcast
		npc.StartCombat(Game.GetPlayer())
	EndIf
EndEvent

Event OnLGDReactEnd(String asEvent, String asTopic, Float afNum, Form akSender)
	Actor npc = akSender as Actor
	If !npc
		Return
	EndIf
	Int i = 0
	While i < GetNumAliases()
		ReferenceAlias a = GetAlias(i) as ReferenceAlias
		If a && a.GetActorReference() == npc
			npc.ClearLookAt()
			a.Clear()
			npc.EvaluatePackage()
		EndIf
		i += 1
	EndWhile
EndEvent

ReferenceAlias Function FindSlot(Actor npc)
	Int i = 0
	ReferenceAlias free = None
	While i < GetNumAliases()
		ReferenceAlias a = GetAlias(i) as ReferenceAlias
		If a
			Actor cur = a.GetActorReference()
			If cur == npc
				Return a
			ElseIf (!cur || cur.IsDead()) && !free
				free = a
			EndIf
		EndIf
		i += 1
	EndWhile
	Return free
EndFunction

; vanilla food (Skyrim.esm FoodCabbage, FoodCarrot, FoodLeek, FoodPotato) flies on a fixed arc from the thrower's hand
; to just in front of the player and vanishes on impact. Not a Havok impulse: measured 19.12., the impulse came before the
; piece's 3D was loaded (lost) or after it had fallen, and each food flew a different way (carrot 30 units, leek 2200).
; Light pieces dropped near the player also come to rest on the player's collision capsule, so they fade instead.
Function ThrowRotten(Actor npc)
	Actor pc = Game.GetPlayer()
	Int[] ids = new Int[4]
	ids[0] = 0x064B3F
	ids[1] = 0x064B40
	ids[2] = 0x0669A5
	ids[3] = 0x064B41
	Int n = Utility.RandomInt(1, 3)
	Int i = 0
	While i < n && !npc.IsDead() && !npc.IsInCombat() && npc.GetDistance(pc) < 1400.0
		Form food = Game.GetFormFromFile(ids[Utility.RandomInt(0, 3)], "Skyrim.esm")
		ObjectReference f = npc.PlaceAtMe(food, 1)
		If f
			Int w = 0
			While !f.Is3DLoaded() && w < 20
				Utility.Wait(0.05)
				w += 1
			EndWhile
			f.SetMotionType(4, False) ; keyframed: the arc decides where it goes, not the physics
			f.MoveTo(npc, 0.0, 0.0, 110.0)
			Float dx = npc.GetPositionX() - pc.GetPositionX()
			Float dy = npc.GetPositionY() - pc.GetPositionY()
			Float len = Math.Sqrt(dx * dx + dy * dy)
			If len < 1.0
				len = 1.0
			EndIf
			; 70 units in front of the player, chest height, a little to the side so the pieces do not stack
			Float side = Utility.RandomFloat(-25.0, 25.0)
			Float tx = pc.GetPositionX() + dx / len * 70.0 - dy / len * side
			Float ty = pc.GetPositionY() + dy / len * 70.0 + dx / len * side
			f.SplineTranslateTo(tx, ty, pc.GetPositionZ() + 75.0, 0.0, 0.0, 0.0, 400.0, 700.0, 720.0)
			Utility.Wait(len / 700.0 + 0.35)
			f.Disable(True)
			f.Delete()
		EndIf
		i += 1
		Utility.Wait(1.5)
	EndWhile
EndFunction
