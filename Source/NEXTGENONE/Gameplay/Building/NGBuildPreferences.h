#pragma once

#include "Engine/LocalPlayer.h"
#include "Misc/ConfigCacheIni.h"

namespace NGBuildPreferences
{
	inline FString Section(const ULocalPlayer& Player)
	{
		return FString::Printf(TEXT("NEXTGENONE.Building.Player%d"), Player.GetIndexInGameInstance());
	}

	inline FString Read(const ULocalPlayer* Player, const TCHAR* Key)
	{
		FString Value;
		if (Player && GConfig)
			GConfig->GetString(*Section(*Player), Key, Value, GGameUserSettingsIni);
		return Value;
	}

	inline void Remember(const ULocalPlayer* Player, const TCHAR* Key, const FString& Value)
	{
		if (!Player || !GConfig || Read(Player, Key) == Value) return;
		GConfig->SetString(*Section(*Player), Key, *Value, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}
