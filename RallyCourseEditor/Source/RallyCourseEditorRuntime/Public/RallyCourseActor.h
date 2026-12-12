#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/SplineComponent.h"
#include "ProceduralMeshComponent.h"
#include "UObject/UnrealType.h"
#include "RallyCourseData.h"
#include "RallyCourseActor.generated.h"

class UPhysicalMaterial;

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

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|Generated")
    TObjectPtr<UProceduralMeshComponent> LaneMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|Generated")
    TObjectPtr<UProceduralMeshComponent> AccessoryMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|Generated")
    TObjectPtr<UProceduralMeshComponent> JunctionMesh;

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

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|Generation")
    void RebuildCourse();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|Generation")
    void RebuildRoadOnly();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|Generation")
    void RebuildLanesOnly();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|Generation")
    void RebuildAccessoriesOnly();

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
    void ApplyGeneratedPhysicalMaterial();
    TArray<int32> GetOrderedSegmentIndices() const;
    bool GetSegmentFrame(const FRallyCourseSegment& Segment, float Alpha, FVector& OutLocation, FVector& OutForward, FVector& OutRight) const;
    float EstimateSegmentDistance(const FRallyCourseSegment& Segment, float Alpha) const;
    FRallyRoadSettings EvaluateSettings(const FRallyCourseSegment& Segment, float Alpha) const;
    FRallyLaneSettings EvaluateLaneSettings(const FRallyCourseSegment& Segment, float Alpha) const;
    float EvaluateLaneCount(const FRallyCourseSegment& Segment, float Alpha) const;
};
