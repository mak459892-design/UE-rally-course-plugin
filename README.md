# Rally Course Editor for Unreal Engine 5.9

UE5.9向けのラリーコース制作プラグインです。道路の中心線をNode、Node間区間をSegment、Segment上の道路設定点をPointとして分離しています。道路周辺はUEのPCG Frameworkで生成し、World PartitionのData Layer／HLOD Layer運用に接続できます。

## 導入

`RallyCourseEditor` フォルダをUE5.9プロジェクトの `Plugins/` にコピーし、Visual Studio project filesを再生成してC++ Editorターゲットをビルドしてください。`ProceduralMeshComponent` と `PCG` プラグインが有効であることを確認してください。レベルに `RallyCourseActor` を配置し、`URallyCourseData` のData Assetを指定して **Rebuild Course** を実行します。

## 最新修正

分岐・閉路で順序が一意でない場合に対応するため、`URallyCourseData::TraversalSegmentOrder` を追加しました。この配列にSegment GUIDを指定すると、接続可能な範囲でその順序を優先し、未指定Segmentは接続関係、`TraversalStartSegmentId`、GUID文字列順の決定的フォールバックで補完します。未知GUID、重複、接続不整合は警告してフォールバックします。TSetの列挙順には依存しません。

物理マテリアルはRoadMesh全体の平均値で上書きしません。表示用RoadMeshはCollision無効とし、Segmentごとの非表示Collision ProceduralMeshを生成します。`FRallyRoadSettings::PhysicalMaterial` がSegment全体で一つに統一されている場合だけ、そのアセットを適用します。Segment内でPointの物理マテリアルが混在する場合、または指定あり／未指定が混在する場合は、全Point境界と区間中点を検査して混在を検出し、誤ったアセットの全面適用を避け、サンプルしたFriction平均値からランタイム `UPhysicalMaterial` を生成して警告します。Junctionでも同じ混在時フォールバックを行い、Collisionパッチ自体は維持します。Point位置ごとの数値摩擦は `GetFrictionAtSegmentAlpha` で取得できます。

付属物は断面三角形の3辺すべてを押し出す方式を廃止しました。断面頂点を位置溶接し、三角形エッジの出現回数を数えて、1回だけ現れる外周エッジだけをSegment沿いに押し出します。開始・終了位置では断面三角形をキャップとして追加し、`bGenerateEndCaps` で端面生成を切り替えられます。

断面三角形はインデックス範囲と面積を検証し、退化三角形を警告付きで除外します。外周頂点の次数を検証して閉じた多角形であることを確認し、2回出現する内部エッジ、3回以上出現する非多様体エッジ、閉路にならない断面は生成前に警告して拒否します。自己交差や複雑な非多様体を自動修復する機能ではないため、インポート前にクリーンな2D断面メッシュへ整理することを推奨します。

## 主な機能

車線の点線パターンは、Segment内だけでなく次Segmentへ進む累積距離も曲線弧長で加算します。クラウンは横断方向を分割した道路頂点へ適用し、Roughnessはコース全体の曲線実距離を入力にした決定的Perlin Noiseで生成します。道路と車線の三角形winding、法線、ローカル座標変換も統一しています。車線はSolid、Dashed、Double、車線幅、高さ、左右位置、点線長、点線間隔、マテリアル、車線数変更区間の連続的な境界移動に対応します。3本以上のSegmentが同一Nodeへ接続する場合は、接続端部を覆うJunctionMeshとCollisionパッチを生成します。

最初のPointより手前では、SegmentのBaseSettings／Base LaneSettingsから最初のPointへ補間し、最後のPointより後ろは最後のPoint設定を維持します。通常の付属物は `FRallyAccessorySettings` の `ImportedProfile` に指定したStatic MeshのLOD0断面を使用し、ProfileのYを道路横方向、Zを高さ方向として、左右、道路端からの距離、高さ、スケール、生成開始／終了位置、マテリアルを反映します。`Category=Fence` かつ `PostMesh` を指定した場合は、断面押し出しではなく弧長ベースで柱を配置し、`PostSpacing` と `PostHeight` を反映します。

## UE5.9 PCG／World Partition環境生成

`RallyCourseActor` の `Course|OpenWorld|PCG` カテゴリで `bEnableEnvironmentGeneration` を有効にし、UE5.9で作成した `EnvironmentPCGGraph` を指定して **Rebuild Environment** または **Rebuild Course** を実行します。`EnvironmentGenerationRadius` はPCG生成範囲の基準となる非表示Boundsへ反映されます。`Clear Environment` で、このActorが生成したPCGコンポーネントを消去できます。

PCGグラフ側では、Surface Sampler／Landscape入力から植生・岩・小物を生成し、道路を避けるマスクや距離条件をグラフに設定してください。UE公式のWorld Partition連携仕様に従い、生成元ActorをData LayerとHLOD Layerへ割り当て、Spawn Actor／Create Target ActorのData Layer Source TypeとHLOD Source TypeをSelfにすると、生成Actorへ同じレイヤーを継承できます。`EnvironmentDataLayerLabel` と `EnvironmentHLODLayerLabel` はプロジェクト側のレイヤー命名を記録する設定値です。Data Layerアセット自体の割り当てはUE5.9 World Settings／Data Layersウィンドウで行います。

UE5.9のConcave Hull、Mesh PartitionとPCG連携改善を利用できるグラフ構成を前提にしています。World Partitionのストリーミング、Data Layer、HLODはLevel側の設定が必要です。プラグインはPCGグラフを自動生成するのではなく、ユーザーが作成したグラフを道路Actorから再生成するブリッジを提供します。

## Landscape heightmap生成、道路切削、道路支持用盛土

`Course|OpenWorld|Landscape` の `TargetLandscape` に対象Landscapeを指定し、`LandscapeRoadCutDepth`、`LandscapeCutWidth`、`LandscapeBlendWidth` を設定して **Rebuild Landscape Heightmap** を実行します。道路の全Segmentを弧長方向にサンプリングし、Landscapeの既存heightmapを読み取って道路中心線に近い範囲だけを道路基準高さ以下へ滑らかに切削します。`bEnableLandscapeFill` を有効にすると、道路基準高さより低い地形を `LandscapeFillWidth` の範囲まで盛り上げ、`LandscapeFillBlendWidth` で周辺地形へ滑らかにつなぎます。盛土の目標高さは道路面より `LandscapeRoadCutDepth` だけ下にし、道路を支える土台として扱います。道路幅は各SampleのPoint設定から取得するため、幅変更・バンク・高低差に追従します。書き戻しにはUE5.9の`FHeightmapAccessor`を使用し、対象LandscapeをDirtyとして保存対象にします。

この処理は既存Landscapeを変更するため、Landscapeアセット／Levelを保存する前にバックアップしてください。Actorには切削・盛土前の対象範囲heightmapと前回適用値を保持します。再実行時に現在値が前回適用値と一致した場合だけ基準heightmapを復元してから再適用します。外部編集を検出した場合は、同じ範囲なら現在値を新しい基準として扱います。外部編集後に切削・盛土範囲が変わった場合は、旧編集の追跡を失わないよう再構築を中止します。`LandscapeMaxEditedVertices` を超える範囲もEditorの長時間処理を避けるため中止します。Landscapeの回転・負スケール・非均一X/YスケールはLandscapeローカル座標と軸別ワールド距離で処理します。盛土を無効にした場合、現実の道路より地形が低い場所は変更せず、切削だけを行います。Landscape Edit Layersが有効な対象は、意図しないレイヤー破壊を避けるため自動変更を拒否します。編集レイヤー対応は後段で追加します。変更にはEditorトランザクションとLandscapeオブジェクトのModifyを使用しますが、Undo／Redoの実機確認はUE5.9環境で必要です。

## 対象外

Landscape Edit Layers対応、heightmapの外部ファイルへの自動バックアップ、盛土の地質レイヤー・法面・排水構造の自動生成、PCGグラフアセットの自動作成、割れ目・ひび割れの生成は次段階です。断面形状のFBX／OBJ／glTFインポートUI、断面形状ライブラリ、3Dビューポート上のNode／Pointハンドルも次段階です。現在はUEへインポート済みのStatic Meshを断面アセットとして指定してください。

Fence柱の基本配置は実装済みですが、Fenceの横桟、柱ごとの個別Collision、標識・反射ポールなどのその他の離散配置型付属物は未完成です。今後は `Sidewalk`／`RetainingWall`／`Curb`／連続レールを断面押し出し系、Fence柱・標識・反射ポールを弧長ベースのStatic Mesh配置系として拡張します。

JunctionMeshは現段階ではNode周辺の境界パッチ方式です。急角度・自己交差・大きく異なる高さやバンクを持つ交差点では生成を警告付きで拒否する場合があります。道路端のトリミング、交差点専用の車線マーキング、複雑な多レベル交差は次段階です。

UE本体がない環境ではUnrealHeaderToolと実コンパイルを実行できません。導入後はUE5.9のC++ Editorターゲットをビルドし、PCGプラグインを有効化したWorld Partition Levelで、PCGグラフのEditor生成・再生成・ストリーミング・HLODを確認してください。
