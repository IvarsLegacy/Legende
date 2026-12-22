Scriptname LGD_Herald Hidden
{Legende - the town herald cries the news. LegendeCore.dll (Herald.cpp) picks the category of the headline in his hold;
the news topics are LegendeWelt.esp 0x8B0 + category (data/herald.json order, "quiet" last).}

Function Cry(Actor akHerald, Int aiCategory) Global
	If !akHerald || akHerald.IsDead() || akHerald.IsInDialogueWithPlayer()
		Return
	EndIf
	Topic t = Game.GetFormFromFile(0x8B0 + aiCategory, "LegendeWelt.esp") as Topic
	If t
		akHerald.Say(t)
	EndIf
EndFunction
