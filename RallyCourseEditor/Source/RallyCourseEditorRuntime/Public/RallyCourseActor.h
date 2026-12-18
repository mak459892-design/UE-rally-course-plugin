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
class UTexture2D;

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyGeologyLayer
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="地質", meta=(DisplayName="レイヤー名", ToolTip="地質レイヤーの名前です。"))
    FName LayerName = TEXT("Fill");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="地質", meta=(DisplayName="厚さ", ToolTip="地質レイヤーの厚さです。", ClampMin="1.0"))
    float Thickness = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="地質")
    TObjectPtr<UMaterialInterface> Material = nullptr;
};

UCLASS(BlueprintType, meta=(DisplayName="ラリーコースActor"))
class RALLYCOURSEEDITORRUNTIME_API ARallyCourseActor : public AActor
{
    GENERATED_BODY()

public:
    ARallyCourseActor();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="コース")
    TObjectPtr<USceneComponent> Root;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="コース")
    TObjectPtr<USplineComponent> CenterlineSpline;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="コース|生成結果")
    TObjectPtr<UProceduralMeshComponent> RoadMesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|外観", meta=(DisplayName="道路マテリアル", ToolTip="生成される道路本体に適用する表示マテリアルです。"))
    TObjectPtr<UMaterialInterface> RoadMaterial;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="コース|生成結果")
    TObjectPtr<UProceduralMeshComponent> LaneMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="コース|生成結果")
    TObjectPtr<UProceduralMeshComponent> AccessoryMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="コース|生成結果")
    TObjectPtr<UProceduralMeshComponent> JunctionMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="コース|編集")
    TObjectPtr<URallyCourseHandleComponent> EditorHandleComponent;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="コース|オープンワールド")
    TObjectPtr<UBoxComponent> EnvironmentGenerationBounds;

    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="コース|オープンワールド")
    TObjectPtr<UPCGComponent> EnvironmentPCGComponent;

    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="コース|物理")
    TObjectPtr<UPhysicalMaterial> GeneratedPhysicalMaterial;

    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="コース|物理")
    TArray<TObjectPtr<UProceduralMeshComponent>> SegmentCollisionMeshes;

    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="コース|物理")
    TArray<TObjectPtr<UProceduralMeshComponent>> JunctionCollisionMeshes;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース", meta=(DisplayName="コースData Asset", ToolTip="Node、Segment、Pointを格納したRallyCourseDataです。"))
    TObjectPtr<URallyCourseData> CourseData;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|編集", meta=(DisplayName="Node挿入対象Segment ID", ToolTip="途中にNodeを挿入するSegmentのIDです。"))
    FGuid SelectedSegmentId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|編集", meta=(DisplayName="Node挿入位置Alpha", ToolTip="選択Segmentのどの位置にNodeを挿入するかです。", ClampMin="0.01", ClampMax="0.99"))
    float SegmentInsertAlpha = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|編集", meta=(DisplayName="先端Node延長距離", ToolTip="道路の先端へ追加するNodeまでの距離です。単位はcmです。", ClampMin="1.0"))
    float NodeExtensionDistance = 1000.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|生成", meta=(DisplayName="Segmentサンプル数", ToolTip="道路曲線を生成するサンプル数です。値を増やすと滑らかになります。"))
    int32 SamplesPerSegment = 16;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|物理", meta=(DisplayName="摩擦Collision細分化", ToolTip="摩擦変化を表現するCollisionメッシュの細かさです。通常は32です。", ClampMin="1", ClampMax="64"))
    int32 CollisionFrictionSubdivisions = 32;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|編集", meta=(DisplayName="編集ハンドルを表示", ToolTip="ビューポートにNode・Pointハンドルを表示します。"))
    bool bShowEditorHandles = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|交差点", meta=(DisplayName="交差点で道路端をトリミング", ToolTip="交差点付近の道路端を短くしてJunctionMeshで接続します。"))
    bool bTrimRoadEdgesAtJunctions = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|交差点", meta=(DisplayName="交差点トリミング距離", ToolTip="交差点Nodeから道路端を内側へ移動する距離です。", ClampMin="0.0"))
    float JunctionRoadTrimDistance = 150.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|生成", meta=(DisplayName="接続角度警告閾値", ToolTip="Segment接続角度がこの値を超えると、接続困難の確認を表示します。単位は度です。", ClampMin="1.0", ClampMax="179.0"))
    float JunctionAngleWarningThreshold = 60.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Accessories|Profile Library", meta=(DisplayName="断面形状ライブラリ", ToolTip="インポートした断面Static Meshの一覧です。"))
    TArray<TObjectPtr<UStaticMesh>> SectionShapeLibrary;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|Accessories|Profile Library", meta=(DisplayName="断面形状インポート先", ToolTip="断面形状を保存するContent Browserのパスです。"))
    FString SectionShapeImportPath = TEXT("/Game/RallyCourse/Profiles");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG", meta=(DisplayName="周辺環境生成を有効化", ToolTip="PCGによる周辺環境生成を有効にします。"))
    bool bEnableEnvironmentGeneration = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG", meta=(DisplayName="環境PCG Graph", ToolTip="周辺環境生成に使用するPCG Graphです。"))
    TObjectPtr<UPCGGraph> EnvironmentPCGGraph;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG", meta=(DisplayName="PCG Graph作成先", ToolTip="自動作成するPCG Graphのアセットパスです。"))
    FString EnvironmentPCGGraphAssetPath = TEXT("/Game/RallyCourse/PCG/PCG_RallyEnvironment");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG", meta=(DisplayName="環境生成半径", ToolTip="コース周辺へ環境を生成する範囲です。", ClampMin="100.0"))
    float EnvironmentGenerationRadius = 50000.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG", meta=(DisplayName="環境Data Layer名", ToolTip="環境用Data Layerの識別名です。"))
    FName EnvironmentDataLayerLabel = TEXT("RallyEnvironment");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|PCG", meta=(DisplayName="環境HLOD Layer名", ToolTip="環境用HLOD Layerの識別名です。"))
    FName EnvironmentHLODLayerLabel = TEXT("RallyEnvironmentHLOD");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(DisplayName="対象Landscape", ToolTip="道路切削・盛土を適用するLandscapeです。"))
    TObjectPtr<ALandscape> TargetLandscape;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Edit Layers", meta=(DisplayName="Landscape Edit Layerを使用", ToolTip="Landscapeの編集レイヤー機能を使用します。"))
    bool bUseLandscapeEditLayer = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Edit Layers", meta=(DisplayName="Landscape Edit Layer名", ToolTip="使用する既存Landscape Edit Layerの名前です。"))
    FName LandscapeEditLayerName = TEXT("RallyCourse");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Edit Layers", meta=(DisplayName="掘削後の地形編集Layer名", ToolTip="Landscape Patchで掘削した後、スカルプトやペイントを行う通常のLandscape Edit Layer名です。"))
    FName LandscapeSculptLayerName = TEXT("RallyCourseSculpt");

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|OpenWorld|Landscape|Edit Layers", meta=(DisplayName="Landscape Patchコンポーネント", ToolTip="道路地形をLandscape Patchの編集レイヤーへ適用する内部コンポーネントです。"))
    TObjectPtr<UActorComponent> LandscapeRoadPatchComponent;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Course|OpenWorld|Landscape|Edit Layers", meta=(DisplayName="Landscape Patch高さTexture", ToolTip="Landscape Patchへ入力するG16高さTextureです。"))
    TObjectPtr<UTexture2D> LandscapeRoadPatchTexture;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Backup", meta=(DisplayName="Heightmapを自動バックアップ", ToolTip="編集前のHeightmapをSavedフォルダへ保存します。"))
    bool bAutomaticallyBackupLandscapeHeightmap = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Backup", meta=(DisplayName="Heightmapバックアップ先", ToolTip="バックアップファイルの保存先です。空欄ならProject/Savedを使用します。"))
    FDirectoryPath LandscapeHeightmapBackupDirectory;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(DisplayName="道路切削深さ", ToolTip="道路より高い地形を下げる深さです。", ClampMin="0.0"))
    float LandscapeRoadCutDepth = 25.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(DisplayName="切削幅", ToolTip="道路周辺で切削する範囲です。", ClampMin="0.0"))
    float LandscapeCutWidth = 1200.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(DisplayName="切削接続幅", ToolTip="切削範囲から元地形へ滑らかにつなぐ幅です。", ClampMin="0.0"))
    float LandscapeBlendWidth = 600.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(DisplayName="Landscape盛土を有効化", ToolTip="道路より低い地形へ盛土します。"))
    bool bEnableLandscapeFill = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(DisplayName="盛土幅", ToolTip="盛土を適用する範囲です。", ClampMin="0.0"))
    float LandscapeFillWidth = 1200.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(DisplayName="盛土接続幅", ToolTip="盛土から元地形へ滑らかにつなぐ幅です。", ClampMin="0.0"))
    float LandscapeFillBlendWidth = 600.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape", meta=(DisplayName="最大編集頂点数", ToolTip="一度のLandscape編集を制限する最大頂点数です。", ClampMin="1"))
    int32 LandscapeMaxEditedVertices = 4000000;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Embankment", meta=(DisplayName="盛土メッシュを生成", ToolTip="道路を支える盛土・法面メッシュを生成します。"))
    bool bGenerateEmbankment = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Embankment", meta=(DisplayName="盛土幅", ToolTip="道路両側へ生成する盛土の幅です。", ClampMin="0.0"))
    float EmbankmentWidth = 1200.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Embankment", meta=(DisplayName="盛土深さ", ToolTip="盛土の深さです。", ClampMin="0.0"))
    float EmbankmentDepth = 300.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Embankment", meta=(DisplayName="法面勾配", ToolTip="盛土法面の勾配です。", ClampMin="0.01"))
    float EmbankmentSlopeRatio = 1.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Course|OpenWorld|Landscape|Embankment", meta=(DisplayName="地質レイヤー一覧", ToolTip="盛土を構成する地質レイヤーの一覧です。"))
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

    UFUNCTION(CallInEditor, BlueprintCallable, Category="コース|生成", meta=(DisplayName="コースを再生成", ToolTip="道路、車線、付属物、交差点をまとめて再生成します。"))
    void RebuildCourse();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="コース|生成", meta=(DisplayName="CenterlineSplineから生成", ToolTip="CenterlineSplineの位置と曲げハンドルをNodeへ取り込み、その形状でコースを再生成します。"))
    void RebuildCourseFromCenterlineSpline();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="コース|生成", meta=(DisplayName="道路だけ再生成", ToolTip="道路本体と道路Collisionだけを再生成します。"))
    void RebuildRoadOnly();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="コース|生成", meta=(DisplayName="車線だけ再生成", ToolTip="車線マーキングだけを再生成します。"))
    void RebuildLanesOnly();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="コース|生成", meta=(DisplayName="付属物だけ再生成", ToolTip="歩道、柵、擁壁、排水構造などを再生成します。"))
    void RebuildAccessoriesOnly();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|OpenWorld|PCG", meta=(DisplayName="周辺環境を再生成", ToolTip="指定したPCG Graphでコース周辺の環境を再生成します。"))
    void RebuildEnvironment();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|OpenWorld|PCG", meta=(DisplayName="周辺環境を削除", ToolTip="このActorが生成したPCG環境を削除します。"))
    void ClearEnvironment();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|OpenWorld|PCG", meta=(DisplayName="環境PCG Graphを作成", ToolTip="指定したパスに環境用PCG Graphアセットを作成します。"))
    void CreateEnvironmentPCGGraphAsset();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|Accessories|Profile Library", meta=(DisplayName="断面形状をインポート", ToolTip="FBX、OBJ、glTF、glBの断面Static Meshをライブラリへ追加します。"))
    void ImportSectionShapeFiles();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|OpenWorld|Landscape", meta=(DisplayName="Landscapeを切削・盛土", ToolTip="道路と付属物の外端に合わせてLandscapeを切削または盛土します。"))
    void RebuildLandscapeHeightmap();

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Course|OpenWorld|Landscape", meta=(DisplayName="掘削後に地形編集を有効化", ToolTip="掘削結果を維持したまま、通常のLandscape Edit Layerを選択してスカルプト・ペイントできる状態にします。"))
    void EnableLandscapeSculptingAfterPatch();

    UFUNCTION(BlueprintCallable, Category="コース|編集")
    FGuid AddNode(const FVector& WorldLocation);

    UFUNCTION(CallInEditor, BlueprintCallable, Category="コース|編集", meta=(DisplayName="道路の先端にNodeを追加", ToolTip="走行順の最後の道路端に新しいNodeとSegmentを追加します。"))
    void AddNodeAtCourseEnd();

    UFUNCTION(BlueprintCallable, Category="コース|編集", meta=(DisplayName="Segment途中にNodeを挿入", ToolTip="指定したSegmentをAlpha位置で2つに分割し、新しいNodeを挿入します。"))
    FGuid InsertNodeIntoSegment(const FGuid& SegmentId, float Alpha);

    UFUNCTION(CallInEditor, BlueprintCallable, Category="コース|編集", meta=(DisplayName="選択SegmentにNodeを挿入", ToolTip="Node挿入対象Segment IDと挿入位置Alphaを使ってSegmentを分割します。"))
    void InsertNodeIntoSelectedSegment();

    UFUNCTION(BlueprintCallable, Category="コース|編集")
    bool RemoveNode(const FGuid& NodeId);

    UFUNCTION(BlueprintCallable, Category="コース|編集")
    bool MoveNode(const FGuid& NodeId, const FVector& NewWorldLocation);

    UFUNCTION(BlueprintCallable, Category="コース|編集")
    FGuid AddPointToSegment(const FGuid& SegmentId, float Alpha);

    UFUNCTION(BlueprintCallable, Category="コース|編集")
    bool MovePointOnSegment(const FGuid& PointId, float Alpha);

    UFUNCTION(BlueprintPure, Category="コース|物理")
    float GetFrictionAtSegmentAlpha(const FGuid& SegmentId, float Alpha) const;

    bool GetEditorSegmentFrame(const FGuid& SegmentId, float Alpha, FVector& OutLocation, FVector& OutForward, FVector& OutRight) const;

#if WITH_EDITOR
    virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
    // Detailsパネルのプロパティ変更による自動再生成では、毎回確認ダイアログを出さない。
    // 明示的に「コースを再生成」を押した場合は通常どおり確認する。
    bool bSkipSharpJunctionWarningForPropertyChange = false;
    bool ConfirmSharpJunctions() const;
    void SyncNodesFromCenterlineSpline();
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
    bool ActivateLandscapeSculptLayerAfterPatch();
#endif
    TArray<int32> GetOrderedSegmentIndices() const;
    bool GetSegmentFrame(const FRallyCourseSegment& Segment, float Alpha, FVector& OutLocation, FVector& OutForward, FVector& OutRight) const;
    float EstimateSegmentDistance(const FRallyCourseSegment& Segment, float Alpha) const;
    FRallyRoadSettings EvaluateSettings(const FRallyCourseSegment& Segment, float Alpha) const;
    float GetContinuousBankAngle(const FRallyCourseSegment& Segment, float Alpha) const;
    FRallyLaneSettings EvaluateLaneSettings(const FRallyCourseSegment& Segment, float Alpha) const;
    float EvaluateLaneCount(const FRallyCourseSegment& Segment, float Alpha) const;
};
