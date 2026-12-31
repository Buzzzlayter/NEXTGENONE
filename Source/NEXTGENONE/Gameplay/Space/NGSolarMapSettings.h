#pragma once

#include "Misc/ConfigCacheIni.h"

namespace NGSolarMap
{
	inline bool ReadSetting(const TCHAR* Key, FString& Value)
	{
		if (GConfig->GetString(TEXT("SolarMap"), Key, Value, GGameIni)) return true;
#if WITH_EDITOR
		FConfigFile LocalGame;
		return FConfigCacheIni::LoadLocalIniFile(LocalGame, TEXT("Game"), true)
			&& LocalGame.GetString(TEXT("SolarMap"), Key, Value);
#else
		return false;
#endif
	}
}
