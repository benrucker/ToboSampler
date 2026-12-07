# TOBO SAMPLER

![TOBO SAMPLER](docs/screenshot.png)

> これは、もとになったREAPER用のTOBO SAMPLER（とぼけがお作）の説明です。このリポジトリのAbleton Live用VST3版「Bebo Sampler」の説明は [README.md](README.md)（英語）にあります。REAPERで使う場合は、[tobokegao/ToboSampler](https://github.com/tobokegao/ToboSampler) から入手してください。

TOBO SAMPLERは、とぼけがおが作った、おもにYTPMV向け（音MADにも使えます）のREAPER用JSFXサンプラーです。音声ファイルか動画ファイルをドロップして鍵盤で鳴らすと、REAPERの動画ウィンドウに、鳴らしている部分の映像が出ます。
tempma1nさんの[OtoSampler](https://github.com/tempma1n/OtoSampler) V1.2（AGPL-3.0）をもとにしていますが、その後大きく作り変えたため、OtoSamplerの音や設定との互換性はありません。

- 5つのエンジン: TAPE（録音のまま）、VOICE（速さを変えずに音の高さを変える、PSOLA）、BEATS（プロジェクトのテンポに合わせて切って鳴らす）、SPECTRAL（和音やパッド向け）、GRAIN（グラニュラー）。
- 8種類のモデルを持つフィルター、音量・フィルター・音の高さのエンベロープ、ビブラート、2つのLFO、最大16声のユニゾン。
- 12個のスロットを持つアルペジエーター、ストラム付きのパターンエディター、トラッカー風のステップの表。
- 動画: サンプラーで鳴らしている部分の映像が、REAPERの動画ウィンドウに出ます。和音の音ごとにマスを分けて映すことも、音ごとに映像を反転・回転させることもできます。スクリプトで、プロジェクトを動画として書き出せます。
- ドットの波形とS・L・Rのフラグ、すべての操作のツールチップ、画面の鍵盤があります。ウィンドウの大きさも変えられます。

スクリプトは主に動画のためのものです。スクリプトを使わなくても、普通のサンプラーとして使えます。ファイルをウィンドウにドロップして、音を鳴らすだけです（「Open Sample」ボタンだけは動画同期のスクリプトを使います）。

このバージョンは元の作者が作ったものではありません。
このバージョンについての質問や不具合の報告は、元の作者ではなく、このリポジトリの[Issues](https://github.com/tobokegao/ToboSampler/issues)へお願いします。

## デモ

- YouTube: https://youtu.be/-zZgzf4ap80
- ニコニコ動画: https://www.nicovideo.jp/watch/sm47130871

## 必要なもの

- REAPER 6.74以降。Windows 11上のREAPER 7.86で試験しました。ほかの環境では試験していません。
- 動画を使うときは、REAPERで開ける動画ファイルが必要です。試験したのはMP4・MOV・MKV・WebM・AVIです。

## 導入

### ReaPackで入れる

REAPERに[ReaPack](https://reapack.com/)を入れておく必要があります。

1. REAPERで「Extensions」>「ReaPack」>「Import repositories...」を選び、次のURLを貼り付けて「OK」を押します。
   `https://github.com/tobokegao/ToboSampler/raw/main/index.xml`
2. 「Extensions」>「ReaPack」>「Browse packages...」を選びます。「Filter」の欄に`TOBO SAMPLER`と入力し、出てきたパッケージを右クリックして「Install」を選び、「Apply」を押します。

ReaPackは、プラグインを`Effects/ToboSampler/Instruments/`に、3つのスクリプトを`Scripts/ToboSampler/Instruments/`に置き、スクリプトをアクションリストに加えます。

### 自分で入れる

1. [Releases](https://github.com/tobokegao/ToboSampler/releases/latest)からZIPファイルをダウンロードします。
2. REAPERで「Options」>「Show REAPER resource path in explorer/finder...」を選びます。
3. ZIPファイル内の`Effects`フォルダーと`Scripts`フォルダーを、開いたフォルダーにコピーし、すでにあるフォルダーと統合（マージ）します（フォルダーごと置き換えないでください）。
   プラグインは`Effects/ToboSampler/`に、スクリプトは`Scripts/ToboSampler/`に入ります。
   `gfx`フォルダーは`ToboSampler.jsfx`の隣に置いたままにしてください。画面の絵はここから読み込みます。
4. 「Actions」>「Show action list...」を開き、「New action」ボタンから「Load ReaScript...」を選び、`Scripts/ToboSampler/`にある3つのスクリプトを読み込みます。

## はじめに

音声ファイルをドロップして使うだけなら、手順1と2は省けます。

1. 「Actions」>「Show action list...」で、アクション`ToboSampler_sync_at_startup.lua`を1回実行します。
   動画の同期がすぐに始まり、次からはREAPERの起動と一緒に始まります。もう一度実行すると、起動時に始めるのをやめます。
2. 「View」>「Video」で動画ウィンドウを出します。動画ウィンドウを右クリックし、「Performance tweaks (experimental)」>「Video cache」>「All media and video FX are not cached」を選びます。
   REAPERの初期設定のままだと、再生中に映像が音より約1秒先に進みます。
3. トラックのFXに「JS: TOBO SAMPLER」を追加します。
4. 音声ファイルか動画ファイルを、プラグインのウィンドウにドロップします。
5. そのトラックで音を鳴らします（MIDIアイテム、録音待機と入力モニターをオンにしたトラックでのMIDI鍵盤、または画面の鍵盤）。

## サンプルの読み込み

- ファイルをウィンドウにドロップするか、「Open Sample」（または空の波形）をクリックして選びます。
  「Open Sample」を使うには、動画同期のスクリプト（`ToboSampler_video_sync.lua`）が動いている必要があります。動いていないときは「DROP A FILE HERE (OR RUN THE SYNC SCRIPT)」と表示されます。
- 試験した形式は、WAV（16・24ビット、32ビット浮動小数点）、AIFF、FLAC、MP3、OGG、Opus、M4Aと、MP4・MOV・MKV・WebM・AVIの音声です。
- ファイルの解析は裏で進みます。ファイルを開くとき、音は一瞬途切れることがあります（MP4を開くのに約0.15秒かかりました）。
- プロジェクトにはファイルの場所が保存されます。ファイルを読み込めないときは「COULD NOT READ THE FILE」と表示され、それまでのサンプルがそのまま残ります。
- 「AUTO ROOT」を押すと、サンプルの音の高さからROOT KEYを決めます。

## 操作

- どの操作にもツールチップがあります。マウスを乗せると、その働きが出ます。
- つまみは、上か右へドラッグすると値が上がり、下か左へドラッグすると下がります。Shiftを押しながらのドラッグで細かく動きます（PITCHはオクターブ単位）。マウスホイールでも回せます。ダブルクリックで初期値に戻ります。
- つまみを右クリックすると数値を入力できます。Enterを押すか、ほかの場所をクリックすると確定します。単位は省いても構いません（`40ms`・`0.1 s`・`-3`・`C4`など）。
- 波形をクリックすると、その位置をSTARTにして、そこから再生します。Ctrl+クリックで、その位置に1周期（波形の1回の繰り返し）のループを作り、LOOPをオンにします。1周期の区切りは、読み込みのときに調べた周期の目印から決めます（目印の数は波形の下に出ます）。ループは最短64サンプルなので、高い音では2周期以上のループになります。ノイズやドラムのように音の高さがはっきりしない音では、目印が正しく取れません。
- Sのフラグをクリックすると、STARTを動かさずに再生します。S・L・Rをドラッグすると、START・ループの始め・ループの終わりが動きます。LとRは、いちばん近い周期の目印に吸い付きます。鍵盤を押すとSTARTから鳴り、そのあとループを繰り返します。ループだけを聴くときは、SをLに合わせてください。
- エンベロープの図は、点をドラッグして操作します。Shiftを押しながらドラッグすると細かく調整でき、点のダブルクリックで初期値に戻ります。
- 鍵盤のボタンで画面に鍵盤を出せます。設定のボタンには、ANIMATIONS・VIDEO TRACKS・NOTE TURNと、POLY・STEAL・SAME NOTE・ANTI-ALIASがあります。
- ウィンドウの大きさを変えると、画面全体が拡大・縮小します。

プラグインのウィンドウを操作している間も、いくつかのキーはREAPERが使います。Spaceで再生が始まり、Escでプラグインのウィンドウが閉じ、Deleteで選んでいるアイテムが消えます。
これらのキーをプラグインに送りたいとき（数値の入力中など）は、プラグインのウィンドウ上部の「+」ボタンを押し、「Send all keyboard input to plug-in」をオンにしてください。

142個のパラメーターは、すべてオートメーションで動かせます。

## エンジン

エンジンのパネルの上にあるメニューで、サンプルの鳴らし方を選びます。

- TAPE: 録音のまま鳴らします。音の高さを変えると、速さも変わります。
- VOICE: 声向けです。速さを変えずに音の高さを変えます（PSOLA）。FLATTENとFORMANTで声の感じを変えられます。
- BEATS: ループやビート向けです。切った断片がプロジェクトのテンポについていきます。
- SPECTRAL: 和音やパッド向けです。TONE・STRETCH・ODD / EVENで倍音の形を変えます。
- GRAIN: サンプルを短い粒（グレイン）の重なりとして鳴らします。操作（SCAN・密度・長さ・窓など）はMODのページにあり、粒は波形の上に表示されます。

## 音作り

- FILTER: CUTOFF・RESONANCE・MORPH・キーによる追従と、専用のエンベロープを持ちます。モデルはMoog 4-pole・Ladder 2-pole・Steiner・Pillow・Rect・Shriek 4-pole・MS-20・nlSVFの8種類です。フィルターの品質を上げると、CPUを多く使います。
- 波形の下のタブ（AMP・FILTER・PITCH・VIB・LFO 1・LFO 2）で、エンベロープ・ビブラート・LFOを表示します。エンベロープにはHOLDとカーブがあります。
- LFO 1・LFO 2: それぞれ1つの行き先を揺らします。行き先は、音の高さ・音量・パン・カットオフ・レゾナンス・モーフ・グラニュラーの操作・ループの位置です。自由な速さか、プロジェクトのテンポに合わせた速さで動き、遅れと立ち上がりも設定できます。
- UNISON: 1音につき最大16声です。デチューン、オクターブと5度の重ね、広がり、混ぜる量を設定できます。
- PLAY: ベンドの幅・グライド・モノです。モノでは、鳴っている鍵を離すと、まだ押さえている中で最後に押した鍵の音に戻ります（モノシンセと同じ鳴り方）。
- 設定のボタン: POLY（同時に鳴らせる音の数、最大32）、STEAL（どの音が譲るか）、SAME NOTE、ANTI-ALIAS。

## 2ページ目（MOD）

![2ページ目](docs/screenshot_mod.png)

「MOD」ボタン（「Open Sample」の隣）を押すと、ウィンドウの下半分が2ページ目に切り替わります。もう一度押すと戻ります。
2ページ目の設定は、1ページ目を表示している間も効いています。

- VELOCITY・NOTE: ベロシティと鍵盤の位置で、音量をどう変えるかのカーブです。
- GRAIN: グラニュラーのエンジンの操作です（GRAINのタグをクリックすると、エンジンがGRAINになります）。
- ARP: アルペジエーターです（ARPのタグをクリックするとオンになります）。

### アルペジエーター

オンにすると、押さえた鍵盤の音を1つずつ順に鳴らします。

- 12個のスロットがあり、それぞれに設定を持ちます。SLOTで、鳴らすスロット（編集するスロット）を選びます。
- SHAPE: Up・Down・Up/Downなどの順番、Chord、いくつかのランダムな順番、Played（鍵盤を押した順）、Pattern。
- RATE（音符の長さ、3連符、付点、またはHz）、TRANSPOSE、OFFSET、REPEATS、GATE、CHANCE、LATCH、THRU、最初からやり直すきっかけ（RETRIGGER）、目標の値へ向かうベロシティ。
- プロジェクトの再生中は、拍の格子に合わせて進みます。ランダムな順番とCHANCEは、書き出すたび同じ鳴り方になります。
- 図には鳴っているスロットのステップが表示され、いま鳴っているステップがオレンジになります。

**パターンエディター**（SHAPEをPatternにして「PATTERN」ボタンを押す）: 行が押さえた鍵盤（0が一番低い音）、列がステップの格子です。

- ダブルクリックでイベントを置き、ドラッグで動かしたり長さを変えたりします。イベントをダブルクリックすると消えます。
- ACCENT: ステップをダブルクリックすると、そのステップで始まるイベントにアクセントが付きます。
- STRUM: ダブルクリックで範囲を置きます。範囲の中で同時に始まる音が、1つずつずれて鳴ります（上向きは低い音から、下向きは高い音から）。
- LENGTHでパターンのステップ数を決め、WRAPで押さえた鍵盤より多い行の扱いを決めます。

**ステップの表**（ARP TABLE、「TABLE」ボタン）: トラッカー風の表です。表は全部で32個あり、スロットごとに使う表を選びます。

- 1行が1ステップです。VOL（そのステップの音の音量、0は鳴らさない）、TSP（半音単位の移調）、2列のコマンドがあります。
- コマンドは次のとおりです。TABLEの画面の説明の行に、指しているマスの働きが出ます。
  - 飛ぶ: A（別の表へ）・B（たまに飛ぶ）・H（行へ飛ぶ）
  - 音の高さ: C（最大7音の和音を回す）・L（スライド）・P（ピッチベンド）・V（ビブラート）
  - 鳴らし方: D（遅らせる）・K（止める）・R（鳴らし直す）・E（音量のエンベロープ）・O（パン）
  - サンプルの位置: X（どこから鳴らすか）・F（鳴っている音のサンプル上の位置を動かす）
  - Z: 直前のコマンドを乱数で変えて繰り返す
- PITCH（FAST・TICK・STEP・DRUM）で、P・V・Lの動き方を決めます。ROWSで、1行をアルペジエーターの1ステップにするか、tickの数（groove・テンポ付き）にするかを選びます。TIEをオンにすると、新しく鳴らさずに、鳴っている音の高さと音量だけを変えます。
- 動画を使うときは、Cが鳴らす音ごとにNOTE TURNも掛かります（[NOTE TURN](#note-turn)を見てください）。

## 動画

### 動画の同期

動画ファイルを読み込んだときは、同期のスクリプト（`ToboSampler_video_sync.lua`）が、その動画をプロジェクト一番上の「TOBO video」トラックに置きます（音量は下げてあります）。
スクリプトはアイテムを動かし、サンプラーがいま鳴らしているコマを動画ウィンドウに出します。再生中は再生位置で、停止中は編集カーソルの位置で合わせます。
何も鳴っていないときは、最後のコマが出たままになります。
試験では、映像と音のずれは1コマ以内でした。

### 和音の映像

初期設定では、動画ウィンドウには一番新しく弾いた音の映像が出ます。和音の音ごとに映像を出したいときは、設定のボタンを押し、「VIDEO TRACKS」を2以上（最大16）にしてください。設定はプロジェクトに保存されます。

2以上にすると、同期のスクリプトがフォルダートラック「TOBO video」と、マスごとのトラック（「TOBO video 1」「TOBO video 2」…）を作ります。フォルダートラックのビデオプロセッサーが、マスを格子状に並べて動画ウィンドウに出します。

- 音は鳴り始めたときに空いている最初のマスに入り、鳴り終わるまでそのマスを使います。
- マスがすべて使われているときは、すでに離した音のマスを新しい音に譲ります。すべての音がまだ押さえられているときは、新しい音の映像は出ません。
- 鳴り終わった音のマスは、最後のコマが出たままになります。まだ一度も使っていないマスは黒です。
- スクリプトで書き出すと、格子もそのまま書き出されます（フォルダートラック「TOBO video (rendered)」）。
- 大きな動画（1080pなど）で多くのトラックを使うと、再生中のREAPERはカクつくことがあります。
- トラック数が2以上のときに書き出せる長さは、最長で約56分です（1のときは約7時間）。

### NOTE TURN

設定のボタンの「NOTE TURN」で、新しい音ごとに映像を左右反転（FLIP）させたり、90度回したり（RIGHT・LEFT、画面いっぱいに切り抜き）できます。ステップの表のCコマンドも、回す和音の音ごとにNOTE TURNを掛けます。

### 動画の書き出し

1. 「File」>「Render...」を開き、動画の形式（MP4など）と書き出す範囲を選んで、「Save settings」を押します。
2. 「Actions」>「Show action list...」で、アクション`ToboSampler_render_video.lua`を実行します。

スクリプトは、まずファイルを書かない空の書き出しをします。このあいだに、プラグインが動画のどこを鳴らしたかを記録します。
次に、その記録に合わせた動画のアイテムをプロジェクト一番上の「TOBO video (rendered)」トラックに並べ、保存した書き出しの設定でプロジェクトを書き出します。

- 空の書き出しのあと、REAPERの書き出しウィンドウが「Finished」と出たまま残ります。閉じて構いません。書き出しのダイアログで「Auto-close all render windows when finished」をオンにすると、自動で閉じます。
- 書き出したあとも、並べたアイテムは再生で確認できます。プロジェクトを編集するか、停止中にサンプラーを弾くと、アイテムは隠れて、いつもの同期映像に戻ります。アイテムは書き出しのたびに作り直します。
- 書き出しは、このスクリプトでしてください。「File」>「Render...」だけで書き出すと、映像はサンプラーに合いません。
- コマの速さ（フレームレート）は、書き出しの設定（FFmpegの動画形式）から取ります。それ以外の形式では、プロジェクトの設定から取ります。
- 試験では、どのコマも元の動画の1コマ以内に合いました。サンプラーで動画を等倍より速く鳴らしている部分では、書き出し1コマのあいだに進むコマ数までずれることがあります（書き出し時のREAPERのタイミングは約20 msぶれます）。

## 困ったとき

- **再生中、映像が音より約1秒先に進む:** 動画ウィンドウを右クリックし、「Performance tweaks (experimental)」>「Video cache」>「All media and video FX are not cached」を選びます。
- **映像が音についてこない:** `ToboSampler_video_sync.lua`を実行します。`ToboSampler_sync_at_startup.lua`を1回実行しても構いません。
- **ウィンドウに「the pictures are missing」と出る:** `gfx`フォルダーを`ToboSampler.jsfx`の隣に置きます。
- **Spaceで再生が始まる、Escでウィンドウが閉じる:** プラグインのウィンドウの「+」メニューで「Send all keyboard input to plug-in」をオンにします。
- **「COULD NOT READ THE FILE」と出る:** ファイルが移動・削除されたか、REAPERで開けない形式です。
- **「TOBO video」のトラックがほかの映像に隠れる:** TOBOのトラックは一番上にあります。「Project settings」>「Video」が「Items in lower numbered tracks replace higher」（初期設定）のときに表示されます。
- **VIDEO TRACKSを2以上にすると、再生中にREAPERがカクつく:** トラック数を減らすか、サイズを小さくした動画ファイルを使います。
- **動画を読み込んだTOBO SAMPLERを2つ使うと、映像が混ざる:** 動画を使うTOBO SAMPLERは、1つのプロジェクトで1つだけにしてください。動画の同期は1つを共有します。

## リポジトリの中身

- `ToboSampler.jsfx`・`gfx/`: プラグインと、その画面の絵です。
- `ToboSampler_video_sync.lua`・`ToboSampler_render_video.lua`・`ToboSampler_sync_at_startup.lua`: 動画のためのスクリプトです。
- `index.xml`: ReaPackの目録です。
- `tools/`: ReaPackの目録とZIPファイルを作る道具です。
- `docs/`: このREADMEの画像です。

## クレジット

- OtoSampler（tempma1n、AGPL-3.0）
- フィルターのモデルは、SaikeさんのFM Filter 2とprotosynthから移したものです（[JoepVanlier/JSFX](https://github.com/JoepVanlier/JSFX)）。ライセンスは[LICENSE_Saike_filters.txt](LICENSE_Saike_filters.txt)にあります。
- ロゴの文字は、Gray GraphicsのQuickExpressの輪郭です（フォントのファイルは含みません）。

## 参考にしたもの

エンベロープのカーブ、LFO、ユニゾン、アルペジエーター、グラニュラーの操作はSerum 2を参考にしました。ARP TABLE（ステップの表）はLittle Sound Dj（LSDj）の表を参考にしました。TOBO SAMPLERには、どちらのコード・プリセット・サンプル・画像も含まれていません。

## 商標

SerumとSerum 2はXfer Recordsの製品です。Little Sound Dj（LSDj）はJohan Kotlinski氏のソフトウェアです。Game Boyは任天堂の商標です。そのほかの製品名は、それぞれの権利者のものです。TOBO SAMPLERは個人の制作物で、Xfer Records、Johan Kotlinski氏、任天堂とは関係がなく、公認や提携も受けていません。

## ライセンス

元のバージョンと同じ[GNU Affero General Public License v3.0](LICENSE)です。
2026年11月〜12月にTobokegaoが改変しました。
