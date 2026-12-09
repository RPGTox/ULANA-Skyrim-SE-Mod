;BEGIN FRAGMENT CODE - Do not edit anything between this and the end comment
;NEXT FRAGMENT INDEX 2
Scriptname ULANA_DialogueInfo Extends TopicInfo Hidden
{ULANA.esp's vanilla dialogue lines (topic ULANADialogueTopic): the command goes to the plugin when the line ends.}

;BEGIN FRAGMENT Fragment_0
Function Fragment_0(ObjectReference akSpeakerRef)
;BEGIN CODE
ULANA.DialogueCommand(akSpeakerRef as Actor, 1) ; Add to ULANA conversation
;END CODE
EndFunction
;END FRAGMENT

;BEGIN FRAGMENT Fragment_1
Function Fragment_1(ObjectReference akSpeakerRef)
;BEGIN CODE
ULANA.DialogueCommand(akSpeakerRef as Actor, 2) ; Remove from ULANA conversation
;END CODE
EndFunction
;END FRAGMENT

;END FRAGMENT CODE - Do not edit anything between this and the begin comment
