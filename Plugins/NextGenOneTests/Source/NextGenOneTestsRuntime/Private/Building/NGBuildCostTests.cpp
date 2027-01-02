#include "CQTest.h"
#include "Components/ActorTestSpawner.h"

#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Inventory/NGPlayerInventoryManagerComponent.h"
#include "Gameplay/Player/NextgenonePlayerState.h"
#include "GameFramework/DefaultPawn.h"
#include "Inventory/NGInventoryItemDefinition.h"
#include "Inventory/NGInventoryItemInstance.h"

#if WITH_DEV_AUTOMATION_TESTS

TEST_CLASS(FNGBuildCostTests, "NextGenOne.Building.Cost")
{
	FActorTestSpawner Spawner;

	TEST_METHOD(Affordability_AggregatesRepeatedItemDefinitions)
	{
		UClass* PSClass = StaticLoadClass(ANextgenonePlayerState::StaticClass(), nullptr,
			TEXT("/Game/Gameplay/BP_NextgenonePlayerState.BP_NextgenonePlayerState_C"));
		ASSERT_THAT(IsNotNull(PSClass));

		ANextgenonePlayerState& PS = Spawner.SpawnActor<ANextgenonePlayerState>(FActorSpawnParameters(), PSClass);
		ASSERT_THAT(IsNotNull(PS.Inventory.Get()));
		ASSERT_THAT(IsTrue(PS.Inventory->InitializeInventory()));
		PS.Inventory->GrantStarterInventory();
		TSubclassOf<UNGInventoryItemDefinition> ItemClass;
		int32 Available = 0;
		for (const auto* Item : PS.Inventory->GetAllItems())
		{
			if (!IsValid(Item) || !Item->GetItemDef()) continue;
			const auto Candidate = Item->GetItemDef();
			const int32 Count = PS.Inventory->GetTotalItemCountByDefinition(Candidate);
			if (Count >= 2)
			{
				ItemClass = Candidate;
				Available = Count;
				break;
			}
			if (Count == 1 && !ItemClass && PS.Inventory->CanAddItemDefinition(Candidate, 1))
			{
				ItemClass = Candidate;
				Available = Count;
			}
		}
		const bool bFoundItemWithTwoOrAddable = !!ItemClass;
		ASSERT_THAT(IsTrue(bFoundItemWithTwoOrAddable));
		if (Available == 1)
		{
			ASSERT_THAT(IsNotNull(PS.Inventory->AddItemDefinition(ItemClass, 1)));
			Available = PS.Inventory->GetTotalItemCountByDefinition(ItemClass);
			ASSERT_THAT(AreEqual(2, Available));
		}
		ASSERT_THAT(IsTrue(Available >= 2));

		ADefaultPawn& Pawn = Spawner.SpawnActor<ADefaultPawn>();
		auto* Build = NewObject<UNGBuildComponent>(&Pawn);
		ASSERT_THAT(IsNotNull(Build));
		Build->BindInventory(PS.Inventory.Get());
		auto* Definition = NewObject<UNGBuildDefinition>();
		auto& First = Definition->BuildCost.AddDefaulted_GetRef();
		First.ItemClass = ItemClass;
		First.Count = Available;
		ASSERT_THAT(IsTrue(Build->CanAffordBlueprint(Definition)));

		auto& Second = Definition->BuildCost.AddDefaulted_GetRef();
		Second.ItemClass = ItemClass;
		Second.Count = 1;
		ASSERT_THAT(IsFalse(Build->CanAffordBlueprint(Definition)));

		Definition->BuildCost[0].Count = Available - 1;
		ASSERT_THAT(IsTrue(Build->CanAffordBlueprint(Definition)));

		Definition->BuildCost[0].Count = MAX_int32;
		Definition->BuildCost[1].Count = MAX_int32;
		const bool bCanAffordLargeCosts = Build->CanAffordBlueprint(Definition);
		ASSERT_THAT(IsFalse(bCanAffordLargeCosts));

		Definition->BuildCost[0].Count = Available;
		Definition->BuildCost[1].Count = 0;
		Definition->BuildCost.AddDefaulted();
		ASSERT_THAT(IsTrue(Build->CanAffordBlueprint(Definition)));
		ASSERT_THAT(AreEqual(Available, PS.Inventory->GetTotalItemCountByDefinition(ItemClass)));
		Build->BindInventory(nullptr);
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS
