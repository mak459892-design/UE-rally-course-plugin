# Rally Course Editor for Unreal Engine 5.4

UE5.4向けのラリーコース制作プラグインです。道路の中心線をNode、Node間区間をSegment、Segment上の道路設定点をPointとして分離しています。

## 導入

`RallyCourseEditor` フォルダをUE5.4プロジェクトの `Plugins/` にコピーし、Visual Studio project filesを再生成してC++ Editorターゲットをビルドしてください。`ProceduralMeshComponent` が有効であることを確認してください。レベルに `RallyCourseActor` を配置し、`URallyCourseData` のData Assetを指定して **Rebuild Course** を実行します。

## 最新修正

車線の点線パターンは、Segment内だけでなく、次Segmentへ進む累積距離も `EstimateSegmentDistance(Segment, 1.0f)` の曲線弧長で加算します。これにより、カーブの多いコースでもSegment境界で点線パターンが直線距離基準へ戻りません。

付属物は断面三角形の3辺すべてを押し出す方式を廃止しました。断面メッシュの三角形エッジを位置溶接してから出現回数で判定し、1回だけ現れる外周エッジだけをSegment沿いに押し出します。位置が重複した断面頂点も許容するため、インポートメッシュの頂点分割による内部辺の再生成を抑制します。

付属物の押し出し頂点はリング間で共有し、隣接する面の法線を各頂点へ累積して正規化します。これにより曲線部でも面ごとの不連続な簡易法線ではなく、接続面を平均化した滑らかなライティングになります。

最初のPointより手前では、SegmentのBaseSettings／Base LaneSettingsから最初のPointへ、PointのAlphaを基準に補間します。道路幅、摩擦係数、凹凸、バンク角、クラウンと、車線幅、高さ、左右位置、点線長、点線間隔が対象です。最初のPoint以降とPoint間は従来どおりPoint値を使い、最後のPointより後ろは最後のPoint設定を維持します。

## 主な機能

クラウンは横断方向を分割した道路頂点へ適用し、Roughnessはコース全体の曲線実距離を入力にした決定的Perlin Noiseで生成します。道路と車線の三角形winding、法線、ローカル座標変換も統一しています。車線はSolid、Dashed、Double、車線幅、高さ、左右位置、点線長、点線間隔、マテリアル、車線数変更区間の連続的な境界移動に対応します。

付属物は `FRallyAccessorySettings` の `ImportedProfile` に指定したStatic MeshのLOD0断面を使用します。ProfileのYを道路横方向、Zを高さ方向として、左右、道路端からの距離、高さ、スケール、生成開始／終了位置、マテリアルを反映します。歩道・柵・擁壁・ガードレール・縁石・カスタムカテゴリを同じ仕組みで扱えます。

## 対象外

道路周辺の地形生成と、割れ目・ひび割れの生成は今回も実装対象外です。断面形状のFBX／OBJ／glTFインポートUI、断面形状ライブラリ、3Dビューポート上のNode／Pointハンドルは次段階です。現在はUEへインポート済みのStatic Meshを断面アセットとして指定してください。

UE本体がない環境ではUnrealHeaderToolと実コンパイルを実行できません。導入後はUE5.4のC++ EditorターゲットをビルドしてAPI差分を確認してください。
