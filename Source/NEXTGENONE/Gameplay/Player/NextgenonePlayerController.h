#pragma once
#include "CoreMinimal.h"
#include "Character/ALSPlayerController.h"
#include "NextgenonePlayerController.generated.h"

UCLASS(PrioritizeCategories = ("ALS", "ALS|Input"))
class NEXTGENONE_API ANextgenonePlayerController : public AALSPlayerController
{
    GENERATED_BODY()
public:
    virtual void SetupInputComponent() override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void OnPossess(APawn* ControlledPawn) override;
    virtual void OnRep_Pawn() override;
    virtual void UpdateRotation(float DeltaTime) override;
	static TSharedRef<SWidget> ExtendMap(class UUILevelMapWidget* Map, TSharedRef<SWidget> LocalMap);
	UFUNCTION(Server, Reliable)
	void ServerJumpToAsteroid(FVector_NetQuantize DestinationCenter);
	DECLARE_MULTICAST_DELEGATE_OneParam(FJumpResult, bool);
	FJumpResult OnJumpResult;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSubclassOf<class UNGFpsOverlayWidget> FpsOverlayClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSubclassOf<class UNGPowerOverlayWidget> PowerOverlayClass;

private:
	UFUNCTION(Client, Reliable)
	void ClientJumpResult(bool bSuccess);
	double NextJumpTime = 0.0;
	FVector PreviousViewUp = FVector::UpVector;
	TWeakObjectPtr<APawn> PreviousInputPawn;
	UPROPERTY(Transient)
	TObjectPtr<class UNGFpsOverlayWidget> FpsOverlay;
	UPROPERTY(Transient)
	TObjectPtr<class UNGPowerOverlayWidget> PowerOverlay;
    void RefreshPawnPresentation();
};
