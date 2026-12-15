#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/SplineComponent.h"
#include "Components/BoxComponent.h"
#include "ProceduralMeshComponent.h"
#include "UObject/UnrealType.h"
#include "Misc/Paths.h"
#include "RallyCourseData.h"
#include "RallyCourseHandleComponent.h"
#include "RallyCourseActor.generated.h"

class UPhysicalMaterial;
class UMaterialInterface;
class UStaticMesh;
class UPCGGraph;
class UPCGComponent;
class ALandscape;

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyGeologyLayer
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geology")
    FName LayerName = TEXT("Fill");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geology", meta=(ClampMin="1.0"))
    float Thickness = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geology")
    TObjectPtr<UMaterialInterface> Material = nullptr;
};

UCLASS(BlueprintType)
class RALLYCOURSEEDITORRUNTIME_API ARallyCourseActor : public AActor
{
    GENERATED_BODY()

public:
    ARallyCourseActor();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course")
    TObjectPtr<USceneComponent> Root;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course")
    TObjectPtr<USplineComponent> CenterlineSpline;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|Generated")
    TObjectPtr<UProceduralMeshComponent> RoadMesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Appearance")
    TObjectPtr<UMaterialInterface> RoadMaterial;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|Generated")
    TObjectPtr<UProceduralMeshComponent> LaneMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|Generated")
    TObjectPtr<UProceduralMeshComponent> AccessoryMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|Generated")
    TObjectPtr<UProceduralMeshComponent> JunctionMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|Editing")
    TObjectPtr<URallyCourseHandleComponent> EditorHandleComponent;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|OpenWorld")
    TObjectPtr<UBoxComponent> EnvironmentGenerationBounds;

    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Course|OpenWorld")
    TObjectPtr<UPCGComponent> EnvironmentPCGComponent;

    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Course|Physics")
    TObjectPtr<UPhysicalMaterial> GeneratedPhysicalMaterial;

    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Course|Physics")
    TArray<TObjectPtr<UProceduralMeshComponent>> SegmentCollisionMeshes;

    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Course|Physics")
    TArray<TObjectPtr<UProceduralMeshComponent>> JunctionCollisionMeshes;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course")
    TObjectPtr<URallyCourseData> CourseData;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Generation")
    int32 SamplesPerSegment = 16;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Physics", meta=(ClampMin="1", ClampMax="64"))
    int32 CollisionFrictionSubdivisions = 32;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Editing")
    bool bShowEditorHandles = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Junctions")
    bool bTrimRoadEdgesAtJunctions = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Junctions", meta=(ClampMin="0.0"))
    float JunctionRoadTrimDistance = 150.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Accessories|Profile Library")
    TArray<TObjectPtr<UStaticMesh>> SectionShapeLibrary;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Accessories|Profile Library")
    FString SectionShapeImportPath = TEXT("/Game/RallyCourse/Profiles");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG")
    bool bEnableEnvironmentGeneration = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG")
    TObjectPtr<UPCGGraph> EnvironmentPCGGraph;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG")
    FString EnvironmentPCGGraphAssetPath = TEXT("/Game/RallyCourse/PCG/PCG_RallyEnvironment");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG", meta=(ClampMin="100.0"))
    float EnvironmentGenerationRadius = 50000.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG")
    FName EnvironmentDataLayerLabel = TEXT("RallyEnvironment");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG")
    FName EnvironmentHLODLayerLabel = TEXT("RallyEnvironmentHLOD");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape")
    TObjectPtr<ALandscape> TargetLandscape;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Edit Layers")
    bool bUseLandscapeEditLayer = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Edit Layers")
    FName LandscapeEditLayerName = TEXT("RallyCourse");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Backup")
    bool bAutomaticallyBackupLandscapeHeightmap = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Backup")
    FDirectoryPath LandscapeHeightmapBackupDirectory;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(ClampMin="0.0"))
    float LandscapeRoadCutDepth = 25.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(ClampMin="0.0"))
    float LandscapeCutWidth = 1200.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(ClampMin="0.0"))
    float LandscapeBlendWidth = 600.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape")
    bool bEnableLandscapeFill = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(ClampMin="0.0"))
    float LandscapeFillWidth = 1200.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(ClampMin="0.0"))
    float LandscapeFillBlendWidth = 600.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(ClampMin="1"))
    int32 LandscapeMaxEditedVertices = 4000000;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Embankment")
    bool bGenerateEmbankment = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Embankment", meta=(ClampMin="0.0"))
    float EmbankmentWidth = 1200.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Embankment", meta=(ClampMin="0.0"))
    float EmbankmentDepth = 300.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Embankment", meta=(ClampMin="0.01"))
    float EmbankmentSlopeRatio = 1.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Embankment")
    TArray<FRallyGeologyLayer> EmbankmentGeologyLayers;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|OpenWorld|Landscape")
    TObjectPtr<ALandscape> LandscapeCutBaselineLandscape;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|OpenWorld|Landscape")
    int32 LandscapeCutBaselineMinX = 0;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|OpenWorld|Landscape")
    int32 LandscapeCutBaselineMinY = 0;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|OpenWorld|Landscape")
    int32 LandscapeCutBaselineMaxX = -1;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|OpenWorld|Landscape")
    int32 LandscapeCutBaselineMaxY = -1;

    // Internal height samples. uint16 arrays are intentionally not reflected because UHT does not expose them to Blueprint.
    TArray<uint16> LandscapeCutBaselineHeightData;

    TArray<uint16> LandscapeCutAppliedHeightData;

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|Generation")
    void RebuildCourse();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|Generation")
    void RebuildRoadOnly();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|Generation")
    void RebuildLanesOnly();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|Generation")
    void RebuildAccessoriesOnly();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|OpenWorld|PCG")
    void RebuildEnvironment();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|OpenWorld|PCG")
    void ClearEnvironment();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|OpenWorld|PCG")
    void CreateEnvironmentPCGGraphAsset();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|Accessories|Profile Library")
    void ImportSectionShapeFiles();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|OpenWorld|Landscape")
    void RebuildLandscapeHeightmap();

    UFUNCTION(BlueprintCallable, Category="Course|Editing")
    FGuid AddNode(const FVector& WorldLocation);

    UFUNCTION(BlueprintCallable, Category="Course|Editing")
    bool RemoveNode(const FGuid& NodeId);

    UFUNCTION(BlueprintCallable, Category="Course|Editing")
    FGuid AddPointToSegment(const FGuid& SegmentId, float Alpha);

    UFUNCTION(BlueprintCallable, Category="Course|Editing")
    bool MovePointOnSegment(const FGuid& PointId, float Alpha);

    UFUNCTION(BlueprintPure, Category="Course|Physics")
    float GetFrictionAtSegmentAlpha(const FGuid& SegmentId, float Alpha) const;

    bool GetEditorSegmentFrame(const FGuid& SegmentId, float Alpha, FVector& OutLocation, FVector& OutForward, FVector& OutRight) const;

#if WITH_EDITOR
    virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
    void UpdateAutoTangents();
    void RebuildSplineFromNodes();
    void BuildRoadMesh();
    void BuildJunctionMesh();
    void BuildLaneMesh();
    void BuildAccessoryMesh();
    void BuildSegmentCollisionMeshes();
    void BuildEnvironmentPCG();
    void ApplyGeneratedPhysicalMaterial();
#if WITH_EDITOR
    void RestorePreviousLandscapeIfTargetChanged();
    bool BackupLandscapeHeightmapToFile(const TArray<uint16>& HeightData, int32 MinX, int32 MinY, int32 MaxX, int32 MaxY) const;
#endif
    TArray<int32> GetOrderedSegmentIndices() const;
    bool GetSegmentFrame(const FRallyCourseSegment& Segment, float Alpha, FVector& OutLocation, FVector& OutForward, FVector& OutRight) const;
    float EstimateSegmentDistance(const FRallyCourseSegment& Segment, float Alpha) const;
    FRallyRoadSettings EvaluateSettings(const FRallyCourseSegment& Segment, float Alpha) const;
    FRallyLaneSettings EvaluateLaneSettings(const FRallyCourseSegment& Segment, float Alpha) const;
    float EvaluateLaneCount(const FRallyCourseSegment& Segment, float Alpha) const;
};
