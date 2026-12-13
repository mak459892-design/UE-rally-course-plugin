#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RallyCourseData.generated.h"

class UStaticMesh;
class UPhysicalMaterial;
class UMaterialInterface;

UENUM(BlueprintType)
enum class ERallyInterpolationMode : uint8
{
    Linear,
    SmoothStep,
    Cubic
};

UENUM(BlueprintType)
enum class ERallyCrownShape : uint8
{
    Flat,
    CenterHigh,
    CenterLow,
    OneSideSlope,
    Custom
};

UENUM(BlueprintType)
enum class ERallyRoadType : uint8
{
    Tarmac,
    Gravel,
    Dirt,
    Snow,
    Custom
};

UENUM(BlueprintType)
enum class ERallyLaneType : uint8
{
    Solid,
    Dashed,
    Double,
    Custom
};

UENUM(BlueprintType)
enum class ERallyAccessoryCategory : uint8
{
    Sidewalk,
    Fence,
    RetainingWall,
    GuardRail,
    Curb,
    Drainage,
    Custom,
    Tunnel
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyInterpolationSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interpolation")
    bool bEnabled = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interpolation", meta=(ClampMin="0.0", ClampMax="1.0"))
    float Strength = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interpolation", meta=(ClampMin="0.0", ClampMax="1.0"))
    float Influence = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interpolation")
    ERallyInterpolationMode Mode = ERallyInterpolationMode::Linear;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyCrownSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crown")
    bool bEnabled = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crown", meta=(ClampMin="-1000.0", ClampMax="1000.0"))
    float Height = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crown")
    float Slope = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crown", meta=(ClampMin="0.0"))
    float Roundness = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crown", meta=(ClampMin="0.0", ClampMax="1.0"))
    float ApexPosition = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crown")
    ERallyCrownShape Shape = ERallyCrownShape::CenterHigh;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyRoadSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road", meta=(ClampMin="0.1"))
    float Width = 800.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road", meta=(ClampMin="0.0"))
    float Friction = 0.85f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road", meta=(ClampMin="0.0"))
    float Roughness = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road")
    float BankAngle = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road")
    ERallyRoadType RoadType = ERallyRoadType::Tarmac;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road|Physics")
    TObjectPtr<UPhysicalMaterial> PhysicalMaterial = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road")
    FRallyCrownSettings Crown;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road|Interpolation")
    FRallyInterpolationSettings WidthInterpolation;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road|Interpolation")
    FRallyInterpolationSettings FrictionInterpolation;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road|Interpolation")
    FRallyInterpolationSettings RoughnessInterpolation;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road|Interpolation")
    FRallyInterpolationSettings BankInterpolation;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Road|Interpolation")
    FRallyInterpolationSettings CrownInterpolation;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyLaneSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lane")
    int32 LaneCount = 2;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lane")
    ERallyLaneType Type = ERallyLaneType::Solid;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lane")
    float LateralOffset = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lane", meta=(ClampMin="0.1"))
    float Width = 10.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lane")
    float HeightOffset = 2.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lane", meta=(ClampMin="0.1"))
    float DashLength = 300.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lane", meta=(ClampMin="0.0"))
    float DashGap = 300.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lane")
    TObjectPtr<UMaterialInterface> Material = nullptr;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyAccessorySettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory")
    bool bEnabled = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory")
    ERallyAccessoryCategory Category = ERallyAccessoryCategory::Custom;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory")
    FName ShapeName = NAME_None;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory")
    TObjectPtr<UStaticMesh> ImportedProfile = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence")
    TObjectPtr<UStaticMesh> PostMesh = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence")
    TObjectPtr<UStaticMesh> RailMesh = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(ClampMin="0", ClampMax="8"))
    int32 RailCount = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(ClampMin="0.0"))
    float RailHeight = 60.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(ClampMin="0.0"))
    float RailSpacing = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(ClampMin="1.0"))
    float PostSpacing = 300.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(ClampMin="1.0"))
    float PostHeight = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence")
    bool bFenceAtSidewalkInnerEdge = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|RetainingWall", meta=(ClampMin="0.0"))
    float RetainingWallEndSlopeLength = 1000.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|RetainingWall", meta=(ClampMin="0.0", ClampMax="89.0"))
    float RetainingWallEndSlopeAngle = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(ClampMin="-1", ClampMax="1"))
    int32 Side = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory")
    float RoadEdgeOffset = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory")
    float HeightOffset = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(ClampMin="0.01"))
    FVector2D Scale = FVector2D(1.0f, 1.0f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(ClampMin="0.0", ClampMax="1.0"))
    float StartAlpha = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(ClampMin="0.0", ClampMax="1.0"))
    float EndAlpha = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory")
    TObjectPtr<UMaterialInterface> Material = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Caps")
    bool bGenerateEndCaps = true;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyCourseNode
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Node")
    FGuid Id;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Node")
    FVector Location = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Node")
    FVector ArriveTangent = FVector::ForwardVector * 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Node")
    FVector LeaveTangent = FVector::ForwardVector * 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Node")
    bool bAutoTangent = true;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyCoursePoint
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Point")
    FGuid Id;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Point")
    FGuid SegmentId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Point", meta=(ClampMin="0.0", ClampMax="1.0"))
    float Alpha = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Point")
    FRallyRoadSettings Settings;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Point")
    FRallyLaneSettings LaneSettings;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyCourseSegment
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment")
    FGuid Id;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment")
    FGuid StartNodeId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment")
    FGuid EndNodeId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment")
    FRallyRoadSettings BaseSettings;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment")
    FRallyLaneSettings LaneSettings;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment")
    TArray<FGuid> PointIds;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment|Accessories")
    TArray<FRallyAccessorySettings> Accessories;
};

UCLASS(BlueprintType)
class RALLYCOURSEEDITORRUNTIME_API URallyCourseData : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course")
    FName CourseName = TEXT("New Rally Course");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Traversal")
    FGuid TraversalStartSegmentId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Traversal")
    TArray<FGuid> TraversalSegmentOrder;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course")
    TArray<FRallyCourseNode> Nodes;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course")
    TArray<FRallyCourseSegment> Segments;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course")
    TArray<FRallyCoursePoint> Points;

    UFUNCTION(BlueprintCallable, Category="Course")
    void EnsureValidIds();

    const FRallyCourseNode* FindNode(const FGuid& Id) const;
    FRallyCourseSegment* FindSegment(const FGuid& Id);
    FRallyCoursePoint* FindPoint(const FGuid& Id);
};
