#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "NGLobbyGameMode.generated.h"

/**
 * Default GameMode for lobby maps.
 * Uses standard Unreal Engine classes with no combat pawn; override HUDClass in a Blueprint child.
 */
UCLASS(Blueprintable)
class NEXTGENONE_API ANGLobbyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ANGLobbyGameMode();
};
