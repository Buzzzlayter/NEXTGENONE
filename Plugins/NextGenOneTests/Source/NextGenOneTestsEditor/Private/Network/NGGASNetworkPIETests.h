#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "NGGASNetworkPIETests.generated.h"

/** Minimal self-contained GameMode for Multiplayer PIE GAS tests (no Blueprint map dependency). */
UCLASS()
class ANGGASPIETestGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ANGGASPIETestGameMode();
};
