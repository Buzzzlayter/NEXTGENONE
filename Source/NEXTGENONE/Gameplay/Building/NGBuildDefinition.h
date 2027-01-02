#pragma once

#include "Engine/DataAsset.h"
#include "Engine/StaticMesh.h"
#include "Inventory/NGInventoryItemDefinition.h"
#include "NGBuildDefinition.generated.h"

class UTexture2D;

UENUM(BlueprintType)
enum class ENGBuildCamera : uint8
{
	KeepCurrent,
	RightShoulder,
	LeftShoulder,
	FirstPerson
};

UENUM(BlueprintType)
enum class ENGBuildPlacementMode : uint8
{
	/** Legacy fallback: uses Snap_ sockets hull or AABB face snap. */
	Auto,
	/** Subnautica-style structural module (Foundation, Room, Corridor, Stairs) connected via explicit ports. */
	GridModule,
	/** Attachment snapped into free slots on structural modules (Window, Door, Hatch, Vent). */
	SlotAttachment,
	/** Interior/platform prop placed freely on surfaces without port/hull snapping. */
	SurfaceProp
};

UENUM(BlueprintType)
enum class ENGBuildPortKind : uint8
{
	Any,
	Corridor,
	FloorEdge,
	WallSlot,
	DoorSlot,
	Vertical
};

USTRUCT(BlueprintType)
struct FNGBuildPort
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	FName Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	FVector Location = FVector::ZeroVector;

	/** Local orientation of the port: +X points outward along the connection normal, +Z is local up. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	ENGBuildPortKind Kind = ENGBuildPortKind::Corridor;

	/** True for wall/roof attachment sockets on a module (Windows/Doors); false for module-to-module structural ports. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	bool bIsAttachmentSlot = false;

	FORCEINLINE FTransform GetLocalTransform() const
	{
		return FTransform(Rotation.Quaternion(), Location);
	}
};

USTRUCT(BlueprintType)
struct FNGBuildCostEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	TSubclassOf<UNGInventoryItemDefinition> ItemClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building", meta=(ClampMin="1"))
	int32 Count = 1;
};

USTRUCT(BlueprintType)
struct FNGBuildPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	TSoftObjectPtr<UStaticMesh> StreamedMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	FTransform Transform;

	FORCEINLINE UStaticMesh* ResolveMesh() const
	{
		return Mesh ? Mesh.Get() : StreamedMesh.LoadSynchronous();
	}
};

UCLASS(BlueprintType)
class NEXTGENONE_API UNGBuildDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	FText Category;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	ENGBuildCamera CameraPreset = ENGBuildCamera::KeepCurrent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	TArray<FNGBuildPart> Parts;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Modular")
	ENGBuildPlacementMode PlacementMode = ENGBuildPlacementMode::Auto;

	bool CanToggleSnap() const
	{
		return PlacementMode == ENGBuildPlacementMode::Auto || PlacementMode == ENGBuildPlacementMode::GridModule;
	}

	bool UsesSnap(bool bRequested) const
	{
		return CanToggleSnap() ? bRequested : PlacementMode == ENGBuildPlacementMode::SlotAttachment;
	}

	/** For SlotAttachment blocks: which slot kind on a GridModule this attachment plugs into. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Modular", meta=(EditCondition="PlacementMode == ENGBuildPlacementMode::SlotAttachment"))
	ENGBuildPortKind AttachmentSlotKind = ENGBuildPortKind::WallSlot;

	/** Explicit connection ports and attachment slots in local definition space. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Modular")
	TArray<FNGBuildPort> Ports;

	/** For SurfaceProp blocks: align Z axis to hit surface normal (e.g. wall lamps/switches) instead of gravity Up. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Modular", meta=(EditCondition="PlacementMode == ENGBuildPlacementMode::SurfaceProp"))
	bool bAlignPropToSurfaceNormal = false;

	/** Extra reach multiplier based on block bounding radius so large modules don't crowd the camera. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Modular", meta=(ClampMin="0", ClampMax="4"))
	float PlacementReachMultiplier = 1.6f;

	/** Automatically extend telescopic legs from bottom corners down to asteroid terrain (Subnautica foundation style). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|SupportLegs")
	bool bGenerateSupportLegs = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|SupportLegs", meta=(EditCondition="bGenerateSupportLegs"))
	TSoftObjectPtr<UStaticMesh> SupportLegMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|SupportLegs", meta=(EditCondition="bGenerateSupportLegs", ClampMin="50"))
	float MaxSupportLegLength = 800.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|SupportLegs", meta=(EditCondition="bGenerateSupportLegs", ClampMin="0"))
	float SupportLegInset = 45.f;

	/** Allow placing this module hovering above sloped terrain as long as at least one support leg reaches ground. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|SupportLegs", meta=(EditCondition="bGenerateSupportLegs"))
	bool bAllowFloatingWithLegs = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Cost")
	TArray<FNGBuildCostEntry> BuildCost;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Cost", meta=(ClampMin="0", ClampMax="1"))
	float RefundRatio = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Integrity", meta=(ClampMin="1"))
	float MaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, Category="Building|Integrity", meta=(ClampMin="0"))
	float BlockWeight = 1.f;

	UPROPERTY(EditDefaultsOnly, Category="Building|Integrity", meta=(ClampMin="0"))
	float BlockMaxHorizontalLoad = 6.f;

	UPROPERTY(EditDefaultsOnly, Category="Building|Integrity", meta=(ClampMin="0"))
	float BlockMaxVerticalLoad = 12.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Power", meta=(ClampMin="0", Units="cm"))
	float PowerChargeRadius = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Power", meta=(ClampMin="0"))
	float PowerChargeRatePerSecond = 0.f;

	bool IsUsable() const;
	FORCEINLINE bool IsFloorPanel() const
	{
		if (PlacementMode != ENGBuildPlacementMode::GridModule) return false;
		int32 Edges = 0;
		for (const FNGBuildPort& Port : Ports)
			if (!Port.bIsAttachmentSlot && Port.Kind == ENGBuildPortKind::FloorEdge) ++Edges;
		return Edges >= 4;
	}
	FBox GetBounds() const;
	FText FormatCostText() const;
	void GetEffectivePorts(TArray<FNGBuildPort>& OutPorts) const;
	static bool ArePortsCompatible(ENGBuildPortKind A, ENGBuildPortKind B);
};

UCLASS(DisplayName="Construction Access")
class NEXTGENONE_API UNGInventoryFragment_Construction : public UNGInventoryItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category="Building")
	bool bEnablesBuilding = false;

	UPROPERTY(EditDefaultsOnly, Category="Building")
	TArray<TObjectPtr<UNGBuildDefinition>> Blueprints;
};
