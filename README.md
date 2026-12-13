# Rally Course Editor for Unreal Engine 5.9

UE5.9向けのラリーコース制作プラグインです。Node、Segment、Pointでコースを定義し、道路メッシュ、車線、付属物、分岐、交差点、Landscape編集、PCGによる周辺環境生成を同じActorから管理します。

## 対応範囲

- Unreal Engine 5.9向けのC++ Editorプラグイン構成
- NodeとSegmentによる直線、曲線、分岐、交差点、閉路
- Pointごとの道路幅、クラウン、バンク、粗さ、摩擦、車線設定の補間
- 道路メッシュと車線マーキングのProcedural Mesh生成
- Sidewalk、Drainage、Curb、RetainingWall、GuardRailなどの連続付属物
- Fenceの柱を弧長ベースで配置
- 交差点Nodeに接続する道路端の自動トリミング
- Landscape heightmapの道路切削、盛土、道路端接続
- Landscape Edit Layersへの書き込みと編集前heightmapの外部バックアップ
- 盛土の法面、地質レイヤー、排水構造の生成
- PCG Graphアセットの自動作成とWorld Partition運用への接続
- FBX、OBJ、glTF、glBによる断面形状のインポート
- 3Dビューポート上のNode／Pointハンドル編集と専用Undo／Redo

## 導入方法

### 1. プラグインを配置する

GitHubからリポジトリを取得します。

```text
git clone https://github.com/mak459892-design/UE-rally-course-plugin.git
```

リポジトリ内の次のフォルダを、UE5.9プロジェクトの`Plugins`へコピーします。

```text
UE-rally-course-plugin/RallyCourseEditor
```

配置後の例です。

```text
MyRallyProject/
├─ MyRallyProject.uproject
└─ Plugins/
   └─ RallyCourseEditor/
      ├─ RallyCourseEditor.uplugin
      └─ Source/
```

### 2. 必要なUEプラグインを有効にする

UE5.9 Editorの **Edit > Plugins** で、少なくとも次を有効にします。

- Procedural Mesh Component
- PCG
- World Partitionを使う場合は、プロジェクト側のWorld Partition関連機能

PCGを使用しない場合でも、プラグインのC++モジュールはPCG型を参照するため、プロジェクト構成に応じてPCGプラグインを有効にしてください。

### 3. C++プロジェクトを生成してビルドする

`.uproject`を右クリックして **Generate Visual Studio project files** を実行します。Visual Studioで`<ProjectName>Editor`ターゲットを選び、`Development Editor`と対象プラットフォームでビルドします。

初回ビルド後にUE Editorを起動し、Content Browserで次のアセットを作成または用意します。

- `RallyCourseData` Data Asset
- 道路用マテリアル
- 車線用マテリアル
- 付属物用Static Meshまたは断面Static Mesh
- 必要に応じてPhysical Material
- 必要に応じてLandscape、PCG Graph、World Partition Data Layer

## 最初のコースを作る手順

1. レベルへ`RallyCourseActor`を配置します。
2. Actorの`CourseData`に`RallyCourseData`を指定します。
3. Data AssetにNodeを追加します。
4. NodeのGUIDを使ってSegmentの`StartNodeId`と`EndNodeId`を設定します。
5. SegmentへPointを追加し、道路幅、路面、車線、付属物を設定します。
6. 分岐や閉路で配列順を固定したい場合は、`TraversalSegmentOrder`へSegment GUIDを指定します。
7. Actorの**Rebuild Course**を実行します。
8. 道路、車線、付属物、交差点パッチを確認します。
9. NodeまたはPointのハンドルをドラッグして形状を調整します。
10. 必要に応じてUE EditorのUndo／Redoを実行します。

再生成時はData Assetの内容を読み直し、RoadMesh、LaneMesh、AccessoryMesh、JunctionMeshを更新します。生成結果を保存する場合は、LevelとData Assetを保存してください。

## Data Assetの設定

### Node

Nodeは道路の接続点です。位置とGUIDを持ちます。複数Segmentが同じNodeへ接続すると、分岐または交差点として扱われます。

`bAutoTangent`を有効にしたNodeでは、Node配列の隣接順ではなく、Segmentの接続関係から接続方向を計算します。分岐では接続Segmentごとの方向を使うため、Nodes配列の並び順に依存しません。

### Segment

Segmentは開始Nodeから終了Nodeまでの道路区間です。Segmentの接続関係は次の値で定義します。

- `StartNodeId`
- `EndNodeId`
- `PointIds`
- `BaseSettings`
- `BaseLaneSettings`
- `Accessories`

`PointIds`とPoints配列の参照がずれた場合は、Data Assetの整合性修復処理でGUIDを確認します。GUIDは重複させないでください。

### Point

PointはSegment上の設定点です。Pointの設定はSegmentのCubic曲線パラメータ（Alpha）で補間されます。Alphaは曲線の実距離そのものではないため、曲率が大きい区間ではAlphaの等間隔と弧長の等間隔は一致しません。

- 最初のPointより前は、BaseSettingsから最初のPointへ補間
- Point間はPointの補間方式に従って補間
- 最後のPointより後は、最後のPoint設定を維持

補間方式にはLinear、SmoothStep、Cubicを使用できます。StrengthとInfluenceは補間結果へ反映されます。

## 道路メッシュと路面設定

道路断面は横方向へ複数分割して生成します。クラウンは左右位置に応じて路面頂点の高さへ反映されます。BankAngleは道路進行方向を軸に断面を回転します。Roughnessはコース全体の弧長を入力にした決定的Perlin Noiseとして生成するため、Segment境界でノイズがリセットされません。

生成頂点はActorのワールド位置を計算した後、ProceduralMeshComponentのローカル座標へ変換します。Actorを移動、回転、拡大縮小してもメッシュ位置がずれない構成です。

道路メッシュの三角形winding、法線、UVを生成します。表示用RoadMeshのCollisionは無効化し、Segment単位の非表示Collision Meshを生成します。

摩擦は次の2系統で扱います。

- Pointの境界とPhysical Material切り替え位置でCollision Meshを分割し、各細分区間のPhysical MaterialまたはFrictionを適用
- Point間の摩擦は、各Physical Material区間を`CollisionFrictionSubdivisions`倍のメッシュサンプル密度で生成します。標準値は32で、1から64まで変更できます。細分化数を増やしても、不要なCollision Componentを細分化数分は作りません。

`GetFrictionAtSegmentAlpha`を使うと、SegmentとAlpha位置から補間済み摩擦値を取得できます。Unreal EngineのPhysical MaterialはCollision Component単位で適用されるため、Point境界と切り替え位置ごとにComponentを分けます。各Component内のメッシュサンプル密度を`CollisionFrictionSubdivisions`で増やします。摩擦値を別のPhysical Materialへ切り替える位置を増やす場合はPointを追加してください。

## 車線マーキング

車線設定では、次の項目を指定できます。

- 車線数
- 車線幅
- 左右位置
- 高さ
- Solid、Dashed、Double
- 点線長
- 点線間隔
- 車線マテリアル
- SegmentまたはPointごとの車線数変更

点線の位置はNode間の直線距離ではなく、曲線の弧長で計算します。Segment境界を越えて累積距離を継続するため、カーブ区間でも点線パターンがずれにくくなっています。

## 付属物の配置

付属物はSegmentごとの`Accessories`へ登録します。付属物には区間、左右、道路端からの距離、断面、幅、高さ、スケール、マテリアルを設定します。

道路内側から外側へ配置する基本順序は次のとおりです。

```text
道路 → Drainage／Curb → Sidewalk → RetainingWall → Fence
```

この順序はデータ上のカテゴリと道路端計算に使用します。付属物同士は同じSegmentに登録でき、Drainage、Sidewalk、Fence、RetainingWallを共存させられます。

### 連続押し出し型

次のカテゴリは断面形状を道路の弧長に沿って押し出します。

- Drainage
- Sidewalk
- Curb
- RetainingWall
- GuardRail
- Fence以外の連続形状付属物

断面三角形の辺を検査し、外周エッジだけを押し出します。内部エッジの重複面は生成しません。始端と終端には`bGenerateEndCaps`に応じて端面を生成します。

### Fence柱

`Category=Fence`で`PostMesh`を指定した場合、Fenceは断面押し出しではなくStatic Mesh柱として配置します。

- `PostSpacing`: 柱間隔
- `PostHeight`: 柱の高さ
- `PostMesh`: 柱のStatic Mesh
- `PostMaterial`: 柱のマテリアル
- `bFenceAtSidewalkInnerEdge`: 有効にすると、同じSideの歩道と重なる区間で、柵を車道端ではなく歩道の車道側端へ配置します。`RoadEdgeOffset`はその境界からの追加オフセットです。
- `RailMesh`: 柱間を接続する横桟のStatic Mesh。ローカルX方向を道路方向として作成します。
- `RailCount`: 各柱間に配置する横桟の本数
- `RailHeight`: 最下段横桟の高さ
- `RailSpacing`: 横桟を複数段配置する場合の高さ間隔

配置距離はSegmentの弧長を使用します。横桟は隣接する柱の実位置を結ぶように区間ごとに伸縮配置されるため、曲線道路でも柱間を接続できます。標識や反射ポールなどの離散配置型付属物は、Fence柱と同じ系統へ拡張できます。

### 擁壁

RetainingWallでは、通常配置と道路下配置を扱います。`HeightOffset`を負にすると道路面より低い位置へ配置できます。道路下配置では擁壁外側下端とLandscape面を同じ高さにします。

擁壁の始端と終端には`RetainingWallEndSlopeLength`を使った斜めの接続を適用できます。`RetainingWallEndSlopeAngle`を0より大きくすると、指定角度から計算した斜辺長を上限にして端部を絞ります。角度は0～89度で指定します。短いSegmentや`RetainingWallEndSlopeLength`の方が短い場合は、実際の端部長が短い方に制限されます。擁壁の天端、外側下端、Landscape接続境界は道路側の付属物構成に応じて計算します。

### トンネル

トンネルは、アップロードした断面Static MeshをSegmentの弧長方向へ押し出して生成します。

1. **Import Section Shape Files**からトンネル断面のFBX、OBJ、glTF、glBを取り込みます。
2. 取り込まれたStatic Meshを`SectionShapeLibrary`から確認します。
3. Segmentの`Accessories`へ付属物を追加します。
4. `Category=Tunnel`を選択します。
5. `ImportedProfile`へトンネル断面を指定します。
6. `StartAlpha`と`EndAlpha`でトンネル区間を指定します。
7. `Scale.Y`で高さ方向、`HeightOffset`で道路面からの高さを調整します。

Tunnelの`Side`は使用せず、道路中心を基準に断面を配置します。断面のY方向幅を基準に、歩道がある場合は道路幅と歩道断面の外端を含む幅へ横方向を自動スケールします。歩道がない場合は道路幅へ合わせます。左右の歩道を同じSegmentへ登録すると、より外側にある歩道外端までをトンネル幅へ反映します。

トンネル断面はY方向が横幅、Z方向が高さです。断面の中心をY=0へ移動してからインポートする必要はありません。プラグインが断面Y範囲の中心を道路中心へ合わせます。トンネル入口と出口は`bGenerateEndCaps`で閉じられます。

## 分岐・交差点と道路端トリミング

3本以上のSegmentが同じNodeへ接続すると、そのNodeを交差点として扱います。交差点では、各道路の端をNode中心まで伸ばさず、`JunctionRoadTrimDistance`の距離だけSegment内部へ移動します。

設定項目は次のとおりです。

- `bTrimRoadEdgesAtJunctions`: 交差点端トリミングの有効化
- `JunctionRoadTrimDistance`: Nodeから除外する距離

距離はSegmentの弧長からAlphaへ変換します。短いSegmentでは最大45%までに制限し、道路全体が消えることを防ぎます。トリミング後の空間はJunctionMeshの境界パッチで接続します。直線交差、分岐、急角度、閉路では、JunctionMeshが各道路端を正しく覆うことを確認してください。

## Landscape heightmap編集

### 基本手順

1. Actorの`TargetLandscape`へ対象Landscapeを指定します。
2. `LandscapeRoadCutDepth`を設定します。
3. `LandscapeCutWidth`と`LandscapeBlendWidth`を設定します。
4. 盛土を使う場合は`bEnableLandscapeFill`を有効にします。
5. `LandscapeFillWidth`と`LandscapeFillBlendWidth`を設定します。
6. **Rebuild Landscape Heightmap**を実行します。

道路中心線、道路端、付属物外端を弧長方向にサンプリングします。歩道、Drainage、Curb、Fence、GuardRailがある場合は、その外端をLandscape接続境界として扱います。通常のRetainingWallでは天端外端を境界とし、道路下配置では擁壁外側下端を境界とします。

地形が道路基準より高い場合は切削します。地形が道路基準より低い場合は、`bEnableLandscapeFill`が有効なときだけ盛土します。境界付近はBlendWidthで周辺地形へ接続します。

### Edit Layersとバックアップ

`bUseLandscapeEditLayer`を有効にし、`LandscapeEditLayerName`へ既存のEdit Layer名を指定します。指定レイヤーが存在しない場合は、既存レイヤーを暗黙作成せず処理を中止します。

`bAutomaticallyBackupLandscapeHeightmap`を有効にすると、編集前のheightmapを`.rallyheightmap`として保存します。保存先を指定しない場合は次のフォルダを使います。

```text
<Project>/Saved/RallyCourseHeightmaps
```

Landscape変更前にLevelとLandscapeアセットを保存し、外部バックアップも保管してください。Undo／RedoとEdit Layer合成結果はUE5.9実機で確認してください。

### 盛土と地質レイヤー

`bGenerateEmbankment`を有効にすると、道路支持用の盛土断面を生成します。`EmbankmentWidth`、`EmbankmentDepth`、`EmbankmentSlopeRatio`で法面を設定できます。`EmbankmentGeologyLayers`には地質レイヤー名、厚さ、マテリアルを指定できます。

排水構造はDrainage付属物として道路端へ連続生成します。歩道、排水構造、柵、擁壁は同じ区間で併用できます。

## PCGとWorld Partition

### PCG Graphを作る

1. `EnvironmentPCGGraphAssetPath`へ作成先を指定します。
2. **Create Environment PCG Graph Asset**を実行します。
3. 作成された`EnvironmentPCGGraph`を確認します。
4. 作成されるGraphは空のアセットです。PCG GraphへLandscape入力、Surface Sampler、植生、岩、小物の生成ノードを追加します。
5. `bEnableEnvironmentGeneration`を有効にします。
6. **Rebuild Environment**または**Rebuild Course**を実行します。

`EnvironmentGenerationBounds`はNode範囲を覆う非表示Boundsです。Node範囲の外側へ`EnvironmentGenerationRadius`を加えます。Nodeがない場合は半径をBoundsのExtentとして使います。

### World Partition運用

World Partition Level側でData LayerとHLOD Layerを作成します。`EnvironmentDataLayerLabel`と`EnvironmentHLODLayerLabel`はプロジェクト側のレイヤー名を記録する設定値です。現状のプラグインは、この2つの名前からData LayerアセットやHLOD Layerを自動検索してActorへ割り当てません。Data Layerアセットの割り当てはWorld SettingsとData Layersウィンドウで行ってください。自動割り当てはUE5.9実機のAPI差異を確認した後に追加する拡張項目です。

PCG Graph側では、道路を避ける距離条件やマスクを設定してください。PCGグラフの生成結果、ストリーミング、HLODの動作はプロジェクトのWorld Partition設定に依存します。

## 断面形状のインポート

**Import Section Shape Files**からFBX、OBJ、glTF、glBを選択します。UEのアセットインポーターを使ってStatic Meshとして取り込み、`SectionShapeLibrary`へ登録します。

断面は次の座標規則で作成してください。

- X: 断面内の任意の奥行き
- Y: 道路横方向
- Z: 高さ方向

内部エッジ、退化三角形、非多様体エッジ、閉路にならない外周は警告して生成対象から除外します。複雑な断面はDCCツール側で重複頂点と内部面を整理してからインポートしてください。

## 3D編集とUndo／Redo

Editor viewportでは、Nodeを黄色、Pointをシアンのハンドルとして表示します。ハンドルをクリックして選択し、移動Widgetでドラッグします。

Node移動ではNode位置を変更します。Point移動では現在のCubic曲線の接線へ移動量を投影し、PointのAlphaを更新します。曲線の終端では後退差分を使います。移動が実際に始まった時点で専用のEditor transactionを作成し、ActorとData AssetをModifyします。

1回のドラッグを1回のUndo単位として扱います。選択だけではUndo履歴を作成しません。Undo／Redo後はコースを再生成し、Data AssetをDirtyとして保存対象にします。

## 検証状況と既知の制限

このリポジトリの実装静的検証は行っています。UE5.9の実機がないため、次の項目は実プロジェクトで確認が必要です。

- UnrealHeaderTool（UHT）
- UnrealBuildTool（UBT）による実コンパイル
- UE EditorでのVisualizer操作
- Node／Point移動のUndo／Redo
- 実Landscapeへのheightmap書き込みとEdit Layer合成
- Landscapeアセットの保存と再起動後の復元
- PCG Graphの実生成、World Partitionストリーミング、HLOD
- 交差点の急角度、極端に短いSegment、異なる高さの組み合わせ
- 複雑な断面Meshのインポート結果

Fence横桟の個別Collision、標識・反射ポールなどの離散付属物、交差点専用の車線マーキング、多層立体交差は対象外です。Fence横桟は表示メッシュとして生成します。

## ライセンスと開発方針

本プラグインはUE5.9のEditorワークフローを中心に開発しています。生成済みメッシュとLandscapeを保存する前に、プロジェクトのバックアップとGit管理を行ってください。変更を加えた場合は、UE5.9のC++ Editorターゲットでビルドし、道路、付属物、Landscape、PCG、Undo／Redoを順番に確認してください。
