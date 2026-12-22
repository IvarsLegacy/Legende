Scriptname LGD_TIF_GuardBeast extends TopicInfo Hidden
{Legende - guard line fragment: the guard recognised you as vampire / werewolf and attacks (as in Skyrim Reputation).}

Message Property Warning Auto

Function Fragment_0(ObjectReference akSpeakerRef)
	Actor guard = akSpeakerRef as Actor
	If !guard
		Return
	EndIf
	guard.SetPlayerResistingArrest()
	Faction crime = guard.GetCrimeFaction()
	If crime
		crime.SetCrimeGoldViolent(1000)
	EndIf
	If Warning
		Warning.Show()
	EndIf
EndFunction
