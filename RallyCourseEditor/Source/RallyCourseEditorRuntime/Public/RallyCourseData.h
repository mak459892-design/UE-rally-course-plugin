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
    Linear UMETA(DisplayName="線形"),
    SmoothStep UMETA(DisplayName="SmoothStep"),
    Cubic UMETA(DisplayName="Cubic")
};

UENUM(BlueprintType)
enum class ERallyCrownShape : uint8
{
    Flat UMETA(DisplayName="平坦"),
    CenterHigh UMETA(DisplayName="中央が高い"),
    CenterLow UMETA(DisplayName="中央が低い"),
    OneSideSlope UMETA(DisplayName="片側傾斜"),
    Custom UMETA(DisplayName="カスタム")
};

UENUM(BlueprintType)
enum class ERallyRoadType : uint8
{
    Tarmac UMETA(DisplayName="舗装"),
    Gravel UMETA(DisplayName="砂利"),
    Dirt UMETA(DisplayName="土"),
    Snow UMETA(DisplayName="雪"),
    Custom UMETA(DisplayName="カスタム")
};

UENUM(BlueprintType)
enum class ERallyLaneType : uint8
{
    Solid UMETA(DisplayName="実線"),
    Dashed UMETA(DisplayName="破線"),
    Double UMETA(DisplayName="二重線"),
    Custom UMETA(DisplayName="カスタム")
};

UENUM(BlueprintType)
enum class ERallyAccessoryCategory : uint8
{
    Sidewalk UMETA(DisplayName="歩道"),
    Fence UMETA(DisplayName="柵"),
    RetainingWall UMETA(DisplayName="擁壁"),
    GuardRail UMETA(DisplayName="ガードレール"),
    Curb UMETA(DisplayName="縁石"),
    Drainage UMETA(DisplayName="排水構造"),
    Custom UMETA(DisplayName="カスタム"),
    Tunnel UMETA(DisplayName="トンネル")
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyInterpolationSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="補間", meta=(DisplayName="有効", ToolTip="この設定または付属物を有効にします。"))
    bool bEnabled = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="補間", meta=(DisplayName="強さ", ToolTip="補間カーブの適用強度です。", ClampMin="0.0", ClampMax="1.0"))
    float Strength = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="補間", meta=(DisplayName="影響範囲", ToolTip="補間カーブが影響する範囲です。", ClampMin="0.0", ClampMax="1.0"))
    float Influence = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="補間", meta=(DisplayName="補間方式", ToolTip="設定値の変化に使用する補間方式です。"))
    ERallyInterpolationMode Mode = ERallyInterpolationMode::Linear;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyCrownSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="クラウン", meta=(DisplayName="有効", ToolTip="この設定または付属物を有効にします。"))
    bool bEnabled = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="クラウン", meta=(DisplayName="高さ", ToolTip="クラウンまたは付属物の高さです。", ClampMin="-1000.0", ClampMax="1000.0"))
    float Height = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="クラウン", meta=(DisplayName="傾斜", ToolTip="路面断面の傾斜量です。"))
    float Slope = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="クラウン", meta=(DisplayName="丸み", ToolTip="クラウン断面の丸みです。", ClampMin="0.0"))
    float Roundness = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="クラウン", meta=(DisplayName="頂点位置", ToolTip="クラウンの頂点位置です。0.5が中央です。", ClampMin="0.0", ClampMax="1.0"))
    float ApexPosition = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="クラウン", meta=(DisplayName="形状", ToolTip="クラウン断面の形状です。"))
    ERallyCrownShape Shape = ERallyCrownShape::CenterHigh;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyRoadSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路", meta=(DisplayName="幅", ToolTip="道路、車線、または断面形状の幅です。", ClampMin="0.1"))
    float Width = 800.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路", meta=(DisplayName="厚さ", ToolTip="道路メッシュの下方向の厚さです。単位はcmです。", ClampMin="0.0"))
    float Thickness = 20.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路", meta=(DisplayName="摩擦係数", ToolTip="路面の摩擦係数です。", ClampMin="0.0"))
    float Friction = 0.85f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路", meta=(DisplayName="凹凸強度", ToolTip="路面に加える決定的な凹凸の強さです。", ClampMin="0.0"))
    float Roughness = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路", meta=(DisplayName="バンク角", ToolTip="道路進行方向を軸にした横傾斜角度です。"))
    float BankAngle = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路", meta=(DisplayName="路面種類", ToolTip="路面の種類です。"))
    ERallyRoadType RoadType = ERallyRoadType::Tarmac;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路|物理", meta=(DisplayName="物理マテリアル", ToolTip="路面の物理挙動に使用するPhysical Materialです。"))
    TObjectPtr<UPhysicalMaterial> PhysicalMaterial = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路", meta=(DisplayName="クラウン", ToolTip="道路断面の丸み・中央高さの設定です。"))
    FRallyCrownSettings Crown;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路|補間", meta=(DisplayName="幅の補間", ToolTip="道路幅の変化に使用する補間設定です。"))
    FRallyInterpolationSettings WidthInterpolation;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路|補間", meta=(DisplayName="摩擦の補間", ToolTip="摩擦係数の変化に使用する補間設定です。"))
    FRallyInterpolationSettings FrictionInterpolation;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路|補間", meta=(DisplayName="凹凸の補間", ToolTip="凹凸強度の変化に使用する補間設定です。"))
    FRallyInterpolationSettings RoughnessInterpolation;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路|補間", meta=(DisplayName="バンクの補間", ToolTip="バンク角の変化に使用する補間設定です。"))
    FRallyInterpolationSettings BankInterpolation;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路|補間", meta=(DisplayName="クラウンの補間", ToolTip="クラウン設定の変化に使用する補間設定です。"))
    FRallyInterpolationSettings CrownInterpolation;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyLaneSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="車線", meta=(DisplayName="車線数", ToolTip="生成する車線マーキングの数です。"))
    int32 LaneCount = 2;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="車線", meta=(DisplayName="種類", ToolTip="車線マーキングの種類です。"))
    ERallyLaneType Type = ERallyLaneType::Solid;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="車線", meta=(DisplayName="横方向オフセット", ToolTip="車線全体を道路横方向へ移動する量です。"))
    float LateralOffset = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="車線", meta=(DisplayName="幅", ToolTip="道路、車線、または断面形状の幅です。", ClampMin="0.1"))
    float Width = 10.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="車線", meta=(DisplayName="厚さ", ToolTip="白線メッシュの下方向の厚さです。単位はcmです。", ClampMin="0.0"))
    float Thickness = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="車線", meta=(DisplayName="道路端の車線を生成", ToolTip="道路の左右端にも車線マーキングを生成します。"))
    bool bGenerateEdgeLines = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="車線", meta=(DisplayName="道路端からの距離", ToolTip="道路端から車線中心までの距離です。単位はcmです。", ClampMin="0.0"))
    float EdgeLineOffset = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="車線", meta=(DisplayName="高さオフセット", ToolTip="路面からの高さです。"))
    float HeightOffset = 2.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="車線", meta=(DisplayName="点線長", ToolTip="点線1本の長さです。", ClampMin="0.1"))
    float DashLength = 300.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="車線", meta=(DisplayName="点線間隔", ToolTip="点線同士の間隔です。", ClampMin="0.0"))
    float DashGap = 300.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="車線", meta=(DisplayName="マテリアル", ToolTip="この要素に使用する表示マテリアルです。"))
    TObjectPtr<UMaterialInterface> Material = nullptr;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyAccessorySettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(DisplayName="有効", ToolTip="この設定または付属物を有効にします。"))
    bool bEnabled = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(DisplayName="付属物種類", ToolTip="歩道、柵、擁壁、排水構造などの種類です。"))
    ERallyAccessoryCategory Category = ERallyAccessoryCategory::Custom;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(DisplayName="形状名", ToolTip="断面形状を識別する名前です。"))
    FName ShapeName = NAME_None;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(DisplayName="インポート断面", ToolTip="押し出しに使用する断面Static Meshです。"))
    TObjectPtr<UStaticMesh> ImportedProfile = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(DisplayName="柵柱メッシュ", ToolTip="Fence柱として配置するStatic Meshです。"))
    TObjectPtr<UStaticMesh> PostMesh = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(DisplayName="横桟メッシュ", ToolTip="Fence柱間を接続する横桟のStatic Meshです。"))
    TObjectPtr<UStaticMesh> RailMesh = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(DisplayName="横桟本数", ToolTip="柱間に配置する横桟の本数です。", ClampMin="0", ClampMax="8"))
    int32 RailCount = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(DisplayName="横桟高さ", ToolTip="最下段横桟の高さです。", ClampMin="0.0"))
    float RailHeight = 60.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(DisplayName="横桟間隔", ToolTip="複数の横桟を配置する際の高さ間隔です。", ClampMin="0.0"))
    float RailSpacing = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(DisplayName="柱間隔", ToolTip="Fence柱を配置する弧長方向の間隔です。", ClampMin="1.0"))
    float PostSpacing = 300.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(DisplayName="柱高さ", ToolTip="Fence柱の高さです。", ClampMin="1.0"))
    float PostHeight = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Fence", meta=(DisplayName="歩道内側端へ配置", ToolTip="歩道がある区間では歩道の車道側端へFenceを配置します。"))
    bool bFenceAtSidewalkInnerEdge = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|RetainingWall", meta=(DisplayName="擁壁端部斜面長", ToolTip="擁壁端部を斜めに接続する最大長さです。", ClampMin="0.0"))
    float RetainingWallEndSlopeLength = 1000.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|RetainingWall", meta=(DisplayName="擁壁端部角度", ToolTip="擁壁端部の斜め接続角度です。", ClampMin="0.0", ClampMax="89.0"))
    float RetainingWallEndSlopeAngle = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(DisplayName="左右", ToolTip="付属物を配置する側です。1が右、-1が左です。", ClampMin="-1", ClampMax="1"))
    int32 Side = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(DisplayName="道路端オフセット", ToolTip="道路端からの追加距離です。"))
    float RoadEdgeOffset = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(DisplayName="高さオフセット", ToolTip="路面からの高さです。"))
    float HeightOffset = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(DisplayName="スケール", ToolTip="断面形状の横・高さ方向の倍率です。", ClampMin="0.01"))
    FVector2D Scale = FVector2D(1.0f, 1.0f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(DisplayName="開始位置Alpha", ToolTip="付属物またはPointの開始位置です。", ClampMin="0.0", ClampMax="1.0"))
    float StartAlpha = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(DisplayName="終了位置Alpha", ToolTip="付属物の終了位置です。", ClampMin="0.0", ClampMax="1.0"))
    float EndAlpha = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory", meta=(DisplayName="マテリアル", ToolTip="この要素に使用する表示マテリアルです。"))
    TObjectPtr<UMaterialInterface> Material = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accessory|Caps", meta=(DisplayName="端面を生成", ToolTip="押し出し形状の始端・終端を塞ぎます。"))
    bool bGenerateEndCaps = true;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyCourseNode
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Node", meta=(DisplayName="ID", ToolTip="他のNode、Segment、Pointから参照される一意なGUIDです。"))
    FGuid Id;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Node", meta=(DisplayName="位置", ToolTip="Nodeのワールド位置です。"))
    FVector Location = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Node", meta=(DisplayName="到着接線", ToolTip="Nodeへ入る道路曲線の接線です。"))
    FVector ArriveTangent = FVector::ForwardVector * 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Node", meta=(DisplayName="出発接線", ToolTip="Nodeから出る道路曲線の接線です。"))
    FVector LeaveTangent = FVector::ForwardVector * 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Node", meta=(DisplayName="接線を自動計算", ToolTip="接続SegmentからNodeの接線を自動計算します。"))
    bool bAutoTangent = true;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyCoursePoint
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Point", meta=(DisplayName="ID", ToolTip="他のNode、Segment、Pointから参照される一意なGUIDです。"))
    FGuid Id;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Point", meta=(DisplayName="Segment ID", ToolTip="このPointが属するSegmentのIDです。"))
    FGuid SegmentId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Point", meta=(DisplayName="位置Alpha", ToolTip="Segment上の位置です。0が始点、1が終点です。", ClampMin="0.0", ClampMax="1.0"))
    float Alpha = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Point", meta=(DisplayName="道路設定", ToolTip="このPoint位置での道路設定です。"))
    FRallyRoadSettings Settings;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Point", meta=(DisplayName="車線設定", ToolTip="このPoint位置での車線設定です。"))
    FRallyLaneSettings LaneSettings;
};

USTRUCT(BlueprintType)
struct RALLYCOURSEEDITORRUNTIME_API FRallyCourseSegment
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment", meta=(DisplayName="ID", ToolTip="他のNode、Segment、Pointから参照される一意なGUIDです。"))
    FGuid Id;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment", meta=(DisplayName="始点Node ID", ToolTip="道路区間の始点NodeのIDです。"))
    FGuid StartNodeId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment", meta=(DisplayName="終点Node ID", ToolTip="道路区間の終点NodeのIDです。"))
    FGuid EndNodeId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment", meta=(DisplayName="基本道路設定", ToolTip="Segment全体の初期道路設定です。"))
    FRallyRoadSettings BaseSettings;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment", meta=(DisplayName="車線設定", ToolTip="このPoint位置での車線設定です。"))
    FRallyLaneSettings LaneSettings;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment", meta=(DisplayName="Point ID一覧", ToolTip="このSegmentに属するPointのID一覧です。"))
    TArray<FGuid> PointIds;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Segment|付属物", meta=(DisplayName="付属物一覧", ToolTip="このSegmentに配置する歩道、柵、擁壁などの一覧です."))
    TArray<FRallyAccessorySettings> Accessories;
};

UCLASS(BlueprintType, meta=(DisplayName="ラリーコースデータ"))
class RALLYCOURSEEDITORRUNTIME_API URallyCourseData : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース", meta=(DisplayName="コース名", ToolTip="コースを識別するための名前です。"))
    FName CourseName = TEXT("New Rally Course");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|走行順", meta=(DisplayName="走行開始Segment", ToolTip="走行順の開始に使用するSegmentのIDです。"))
    FGuid TraversalStartSegmentId;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース|走行順", meta=(DisplayName="走行順Segment一覧", ToolTip="分岐や閉路で使用するSegmentの走行順を指定します。"))
    TArray<FGuid> TraversalSegmentOrder;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース", meta=(DisplayName="Node一覧", ToolTip="道路の接続点、始点、終点、分岐点の一覧です。"))
    TArray<FRallyCourseNode> Nodes;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース", meta=(DisplayName="Segment一覧", ToolTip="NodeとNodeを結ぶ道路区間の一覧です。"))
    TArray<FRallyCourseSegment> Segments;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="コース", meta=(DisplayName="Point一覧", ToolTip="Segment途中の道路・車線設定点の一覧です。"))
    TArray<FRallyCoursePoint> Points;

    UFUNCTION(BlueprintCallable, Category="コース")
    void EnsureValidIds();

    const FRallyCourseNode* FindNode(const FGuid& Id) const;
    FRallyCourseSegment* FindSegment(const FGuid& Id);
    FRallyCoursePoint* FindPoint(const FGuid& Id);
};
