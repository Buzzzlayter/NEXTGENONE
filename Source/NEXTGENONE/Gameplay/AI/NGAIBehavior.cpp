#include "Gameplay/AI/NGAIBehavior.h"

#include "Gameplay/AI/NGAIController.h"

ANGAIController* UNGAIBehavior::GetController() const
{
	return Context.Get();
}

UWorld* UNGAIBehavior::GetWorld() const
{
	if (const ANGAIController* Controller = Context.Get())
	{
		return Controller->GetWorld();
	}
	return Super::GetWorld();
}

void UNGAIBehavior::SetControllerContext(ANGAIController* InController)
{
	Context = InController;
}
