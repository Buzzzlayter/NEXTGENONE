// Copyright (c) 2024 Gamecentric, All rights reserved

#pragma once

#include "CoreMinimal.h"
#include <Subsystems/EngineSubsystem.h>
#include "GCFSMSubsystem.generated.h"

class UGCFSMRootState;

/**
 * 
 */
UCLASS()
class GCFSM_API UGCFSMSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	static UGCFSMRootState* GetOrMakeRootStateFromContext(UObject* context, bool bPersistent = false);
	static UGCFSMRootState* GetRootStateFromContext(UObject* context, bool verbose = false);
	static bool CanUsePersistentContextClass(const UClass& ContextClass);
	static void StopPersistentFSMs(UObject* Context);
	static void StopPersistentContexts(bool bPIEOnly);
	static void ReleaseEmptyPersistentRoot(UGCFSMRootState* Root);

protected:
	virtual void Initialize(FSubsystemCollectionBase& collection) override;
	virtual void Deinitialize() override;
	
private:
	static UGCFSMSubsystem* instance;
	bool bDeinitializing = false;

	UPROPERTY(Transient)
	TMap<uint64, TObjectPtr<UGCFSMRootState>> activeContexts;
	
	void OnPreGarbageCollect();
	void OnWorldCleanup(UWorld* world, bool sessionEnded, bool cleanupResources);
};
