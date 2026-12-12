# Rally Course Editor for Unreal Engine 5.4

UE5.4向けのラリーコース制作プラグインです。道路の中心線をNode、Node間区間をSegment、Segment上の道路設定点をPointとして分離しています。

## 導入

`RallyCourseEditor` フォルダをUE5.4プロジェクトの `Plugins/` にコピーし、Visual Studio project filesを再生成してC++ Editorターゲットをビルドしてください。`ProceduralMeshComponent` が有効であることを確認してください。レベルに `RallyCourseActor` を配置し、`URallyCourseData` のData Assetを指定して **Rebuild Course** を実行します。

## 今回の修正

道路と車線の三角形 winding を表面が上向きになる順序へ統一し、ローカル変換後も対応する法線を使用します。クラウンは横断方向を分割した頂点へ適用し、RoughnessはSegment番号ではなくコース全体の曲線実距離を入力にした決定的Perlin Noiseで生成します。これによりSegment境界でノイズ座標がリセットされません。

点線の距離もNode間の直線距離ではなく、Cubic曲線を32分割して求めた近似弧長を使います。道路凹凸と車線パターンで同じ距離基準を共有します。補間設定は前側Point固定ではなく、前後PointのStrength、Influence、Modeを補間区間の位置に応じて合成します。

車線数は切り替え区間で連続値として評価し、境界位置を段階的に移動させます。Solid、Dashed、Double、車線幅、高さ、左右位置、点線長、点線間隔、マテリアルを独立車線メッシュへ反映します。

付属物は `FRallyAccessorySettings` の `ImportedProfile` に指定したStatic MeshのLOD0断面を読み込み、ProfileのYを横方向、Zを高さ方向としてSegment沿いに押し出します。左右、道路端からの距離、高さ、スケール、生成開始／終了位置、マテリアルに対応します。歩道・柵・擁壁・ガードレール・縁石・カスタムカテゴリを同じ仕組みで扱えます。生成は `Rebuild Accessories Only` または `Rebuild Course` から実行します。

## 対象外

道路周辺の地形生成と、割れ目・ひび割れの生成は今回も実装対象外です。断面形状のFBX／OBJ／glTFインポートUI、断面形状ライブラリ、3Dビューポート上のNode／Pointハンドルは次段階です。現在はUEへインポート済みのStatic Meshを断面アセットとして指定してください。

UE本体がない環境ではUnrealHeaderToolと実コンパイルを実行できません。導入後はUE5.4のC++ EditorターゲットをビルドしてAPI差分を確認してください。
