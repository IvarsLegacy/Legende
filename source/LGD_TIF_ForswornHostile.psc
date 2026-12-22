Scriptname LGD_TIF_ForswornHostile extends TopicInfo Hidden
{Legende - Forsworn comment fragment: the Forsworn turn on the player for now and the speaker attacks
(Skyrim Reputation SetForswornTempEnemy + StartCombat; the allegiance itself is in LegendeCore.dll).}

Function Fragment_0(ObjectReference akSpeakerRef)
	LGD_Core.ForswornTempEnemy()
	Actor a = akSpeakerRef as Actor
	If a
		a.StartCombat(Game.GetPlayer())
	EndIf
EndFunction
