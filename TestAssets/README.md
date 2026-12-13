# Rally Course UE5.9 テスト用メッシュ

UE5.9へOBJをインポートして、色で各付属物を識別するための最小テスト素材です。

| ファイル | 色 | 用途 |
|---|---|---|
| `FencePost_Blue.obj` | 青 | Fenceの`PostMesh` |
| `FenceRail_Red.obj` | 赤 | Fenceの`RailMesh` |
| `SidewalkProfile_Green.obj` | 緑 | Sidewalkの`ImportedProfile` |
| `RetainingWallProfile_Gray.obj` | 灰 | RetainingWallの`ImportedProfile` |
| `TunnelProfile_Orange.obj` | 橙 | Tunnelの`ImportedProfile` |

## インポート

1. UE5.9のContent Browserで`TestAssets`フォルダを作成します。
2. 各OBJをインポートします。
3. OBJインポート時は、必要に応じてImport Materialsを有効にします。
4. 色が付かない場合は、同名の`M_*.mtl`の色を参考にマテリアルを作成して割り当てます。

## Fence設定

- `Category=Fence`
- `PostMesh=FencePost_Blue`
- `RailMesh=FenceRail_Red`
- `PostSpacing=300`
- `PostHeight=300`
- `RailCount=1`
- `RailHeight=150`
- `RailSpacing=100`
- `Side=1`
- `StartAlpha=0`
- `EndAlpha=1`

歩道と車道の間へ配置する場合は、同じSegment・同じSideにSidewalkを登録し、`bFenceAtSidewalkInnerEdge=true`にします。

## Sidewalk設定

- `Category=Sidewalk`
- `ImportedProfile=SidewalkProfile_Green`
- `Side=1`
- `Scale=(1,1)`
- `StartAlpha=0`
- `EndAlpha=1`

## RetainingWall設定

- `Category=RetainingWall`
- `ImportedProfile=RetainingWallProfile_Gray`
- `Side=1`
- `HeightOffset=0`
- `RetainingWallEndSlopeLength=1000`
- `RetainingWallEndSlopeAngle=45`
- `StartAlpha=0`
- `EndAlpha=1`

## Tunnel設定

- `Category=Tunnel`
- `ImportedProfile=TunnelProfile_Orange`
- `Side=0`
- `StartAlpha=0.25`
- `EndAlpha=0.75`
- `Scale=(1,1)`
- `bGenerateEndCaps=true`

断面メッシュは、Fence柱・横桟だけが立体キューブです。Sidewalk、RetainingWall、Tunnelは、プラグインが外周を道路方向へ押し出すための平面断面です。

## Data Assetについて

この環境ではUE固有の`.uasset`を直接生成できません。`RallyCourseData`はUE5.9 Editorで作成し、上記の設定を入力してください。現在のプラグインはGitHubから取得できます。
