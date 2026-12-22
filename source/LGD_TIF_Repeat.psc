Scriptname LGD_TIF_Repeat extends TopicInfo Hidden
{Legende - greeting line fragment: blocks this kind of comment for a while (Skyrim Reputation's repeat timer).}

GlobalVariable Property NextAllowed Auto
GlobalVariable Property GameDaysPassed Auto
Float Property Days Auto

Function Fragment_0(ObjectReference akSpeakerRef)
	NextAllowed.SetValue(GameDaysPassed.GetValue() + Days)
EndFunction
