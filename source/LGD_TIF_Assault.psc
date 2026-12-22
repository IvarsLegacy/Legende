Scriptname LGD_TIF_Assault extends TopicInfo Hidden
{Legende - greeting line fragment: the speaker raises the alarm and attacks (Skyrim Reputation: guards and Vigilants
against a suspected vampire, SendAssaultAlarm in SR's fragments).}

Function Fragment_0(ObjectReference akSpeakerRef)
	Actor a = akSpeakerRef as Actor
	If a
		a.SendAssaultAlarm()
	EndIf
EndFunction
