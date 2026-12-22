Scriptname LGD_Watch extends Quest
{Legende: ETHOS watch taken over (ETHOS_OutcastWatch, Claude 2026-12-07).
Hostility itself is left to the engine: the outcast faction is an enemy of every hold, so guards attack and citizens
flee when they see the player, like in any hostile town. Only at the moment the player becomes an outcast, people
who are already looking at the player get one nudge (they would not re-judge the player otherwise). No polling.
Halo, horns (+-480) and the aura (+-300) are put back once when something can have taken them off: a save loaded,
armor put on again, a race switch, a location change (LGD_PlayerAlias -> LGD_Overlays.WakeWatch). No timer loop.}

Function Provoke(Actor a, Actor player)
	If a && a != player && !a.IsDead() && !a.IsInCombat() && !a.IsPlayerTeammate() && a.GetFactionReaction(player) == 1
		Float d = a.GetDistance(player)
		If d < 4000.0 && (d < 800.0 || a.HasLOS(player))
			a.StartCombat(player)
		EndIf
	EndIf
EndFunction

; one pass when the player has just become an outcast
Function ProvokeWatchers()
	Actor player = Game.GetPlayer()
	Actor[] list = PO3_SKSEFunctions.GetActorsByProcessingLevel(0)
	If list
		Int i = 0
		While i < list.Length
			Provoke(list[i], player)
			i += 1
		EndWhile
	EndIf
EndFunction

Function Kick(Float delay = 1.0)
	RegisterForSingleUpdate(delay)
EndFunction

Event OnInit()
	RegisterForSingleUpdate(3.0)
EndEvent

Event OnUpdate()
	Actor player = Game.GetPlayer()
	If !player
		Return
	EndIf
	Float v = LGD_Overlays.Value()
	If v >= LGD_Overlays.HeadThreshold() || v <= -LGD_Overlays.HeadThreshold()
		LGD_Overlays.HeadVisuals(player, v)
	EndIf
	; 1.2: the aura (haze/swarm) is a visual effect that a loaded save doesn't keep - put it back while earned
	If v >= 300.0 || v <= -300.0
		LGD_Overlays.Aura(player, v, LGD_Overlays.LookOn())
	EndIf
EndEvent
