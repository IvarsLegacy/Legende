;BEGIN FRAGMENT CODE - Do not edit anything between this and the end comment
;NEXT FRAGMENT INDEX 1
Scriptname LGD_TIF_BuyTitle Extends TopicInfo Hidden
{Legende - herald dialogue: buys the title (index = data/herald.json proclamations order) and takes the gold.}

;BEGIN FRAGMENT Fragment_0
Function Fragment_0(ObjectReference akSpeakerRef)
Actor akSpeaker = akSpeakerRef as Actor
;BEGIN CODE
Int price = LGD_Core.BuyTitleIndex(TitleIndex)
If price > 0
	Game.GetPlayer().RemoveItem(Game.GetForm(0x0000000F), price)
EndIf
;END CODE
EndFunction
;END FRAGMENT

;END FRAGMENT CODE - Do not edit anything between this and the begin comment

Int Property TitleIndex Auto
