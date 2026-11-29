#include "CQTest.h"
#include "Components/ActorTestSpawner.h"

#include "Gameplay/Inventory/NGPlayerInventoryManagerComponent.h"
#include "Gameplay/Player/NextgenonePlayerState.h"
#include "GameplayTags/NGGameplayTags.h"
#include "Inventory/NGInventoryItemDefinition.h"
#include "Inventory/NGInventoryItemInstance.h"

#if WITH_DEV_AUTOMATION_TESTS

TEST_CLASS(FNGInventoryIntegrationTests, "NextGenOne.Inventory.Integration")
{
	FActorTestSpawner Spawner;

	TEST_METHOD(ItemInstance_StatStacks_AddRemoveAndZeroClamp)
	{
		UNGInventoryItemInstance& Item = Spawner.SpawnObject<UNGInventoryItemInstance>();
		ASSERT_THAT(IsFalse(Item.HasStatTag(TAG_NGMagazineAmmo)));
		ASSERT_THAT(AreEqual(0, Item.GetStatTagStackCount(TAG_NGMagazineAmmo)));

		Item.AddStatTagStack(TAG_NGMagazineAmmo, 12);
		ASSERT_THAT(IsTrue(Item.HasStatTag(TAG_NGMagazineAmmo)));
		ASSERT_THAT(AreEqual(12, Item.GetStatTagStackCount(TAG_NGMagazineAmmo)));

		// Adding non-positive stack count must be a no-op.
		Item.AddStatTagStack(TAG_NGMagazineAmmo, 0);
		Item.AddStatTagStack(TAG_NGMagazineAmmo, -5);
		ASSERT_THAT(AreEqual(12, Item.GetStatTagStackCount(TAG_NGMagazineAmmo)));

		// Partial removal decrements count; removing >= remaining clears tag.
		Item.RemoveStatTagStack(TAG_NGMagazineAmmo, 5);
		ASSERT_THAT(AreEqual(7, Item.GetStatTagStackCount(TAG_NGMagazineAmmo)));

		Item.RemoveStatTagStack(TAG_NGMagazineAmmo, 20);
		ASSERT_THAT(IsFalse(Item.HasStatTag(TAG_NGMagazineAmmo)));
		ASSERT_THAT(AreEqual(0, Item.GetStatTagStackCount(TAG_NGMagazineAmmo)));
	}

	TEST_METHOD(PlayerInventory_MoveBetweenActionAndStorage_PreservesItemAndUpdatesSlots)
	{
		UClass* PSClass = StaticLoadClass(ANextgenonePlayerState::StaticClass(), nullptr,
			TEXT("/Game/Gameplay/BP_NextgenonePlayerState.BP_NextgenonePlayerState_C"));
		ASSERT_THAT(IsNotNull(PSClass));

		ANextgenonePlayerState& PS = Spawner.SpawnActor<ANextgenonePlayerState>(FActorSpawnParameters(), PSClass);
		ASSERT_THAT(IsNotNull(PS.Inventory.Get()));
		ASSERT_THAT(IsTrue(PS.Inventory->InitializeInventory()));
		PS.Inventory->GrantStarterInventory();
		ASSERT_THAT(IsTrue(PS.Inventory->GetSlotCount() > 0));

		// Find first occupied Action slot (starter weapon or item) and an available Storage slot.
		int32 ActionSlot = INDEX_NONE;
		UNGInventoryItemInstance* MovingItem = nullptr;
		for (int32 Ordinal = 0; ; ++Ordinal)
		{
			const int32 Candidate = PS.Inventory->FindSlotByTag(TAG_NGSlotAction, Ordinal);
			if (Candidate == INDEX_NONE)
			{
				break;
			}
			if (UNGInventoryItemInstance* Item = PS.Inventory->GetItemAtSlot(Candidate))
			{
				ActionSlot = Candidate;
				MovingItem = Item;
				break;
			}
		}
		ASSERT_THAT(IsNotNull(MovingItem));

		const int32 StorageSlot = PS.Inventory->FindFirstAvailableSlot(MovingItem->GetItemDef(), 1, TAG_NGSlotStorage);
		ASSERT_THAT(AreNotEqual(INDEX_NONE, StorageSlot));

		// Move item from Action -> Storage and back -> Action.
		ASSERT_THAT(IsTrue(PS.Inventory->MoveEquipmentItemOnServer(MovingItem, StorageSlot)));
		ASSERT_THAT(AreEqual(StorageSlot, PS.Inventory->GetSlotIndex(MovingItem)));
		ASSERT_THAT(IsNull(PS.Inventory->GetItemAtSlot(ActionSlot)));

		ASSERT_THAT(IsTrue(PS.Inventory->MoveEquipmentItemOnServer(MovingItem, ActionSlot)));
		ASSERT_THAT(AreEqual(ActionSlot, PS.Inventory->GetSlotIndex(MovingItem)));
		ASSERT_THAT(IsNull(PS.Inventory->GetItemAtSlot(StorageSlot)));
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS
