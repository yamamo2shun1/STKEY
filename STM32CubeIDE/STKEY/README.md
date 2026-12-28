# STKEY

STKEY メイン基板（STM32G474CET6）の本番ファームウェア。
UF2 ブートローダー（`../STKEY_Boot`）から起動する。単体では動かない。

今はキーボードとして使える段階。キーマップ、レイヤー、スティックは [C4NDY STK](https://github.com/yamamo2shun1/C4NDY) と同じ形で動き、設定用 HID（[Confiseur](https://github.com/yamamo2shun1/Confiseur) の通信仕様）でキーマップを読み書きして Flash に保存できる。エンコーダーは MIDI の Control Change を送り、RGB LED は選んでいる側を表示する。

## 書き換え

### UF2（ふだんの方法）

1. SW42（USER_SW）を押したまま USB ケーブルを挿す。ドライブ `STKEYBOOT` が現れる。このファームウェアが動いているときは、設定用 HID のコマンド 0xFA（下の「設定」）でも入れる。
2. `build/Release/STKEY.uf2` を `STKEYBOOT` にコピーする。書き込みが終わると自動でリセットし、このファームウェアが起動する。

詳しくは `../STKEY_Boot/README.md`。

### J-Link（開発中）

```powershell
.\jlink\flash.ps1            # build/Debug/STKEY.hex
.\jlink\flash.ps1 Release
```

ブートローダーが書き込まれている必要がある。ブートローダーのメタデータのページ（0x0807F000）を消してから書くので、ブートローダーは CRC を確かめずに起動する。設定の領域（0x0807B000〜0x0807EFFF）は消さない。

## USB

| 項目 | 内容 |
|---|---|
| VID / PID | 0x31BF / 0x0005 |
| bcdDevice | 0x0096（`STKEY_FW_BCD`、ファームウェア 0.9.6） |
| 文字列 | "Yamamoto Works Ltd." / "STKEY"、シリアルは MCU の UID |

| インターフェース | 内容 | エンドポイント |
|---|---|---|
| 0 | HID キーボード（ブートプロトコル、レポート ID なし、8 バイト） | IN 0x81、1ms |
| 1 | 設定用 HID（ベンダー定義 0xFF00、レポート ID なし、IN / OUT とも 32 バイト） | OUT 0x02 / IN 0x82、10ms |
| 2、3 | MIDI（Audio Control + MIDI Streaming、ケーブル 1 本） | OUT 0x03 / IN 0x83、64 バイト |

- 設定用 HID は C4NDY STK と同じ形で、Confiseur の通信仕様を載せている（下の「設定」）。[STKEY Configurator](https://stkey.jumbleq.io/configurator/)（ブラウザ、`../../web`）も WebHID でこれを使う。
- MIDI はエンコーダー用（下の「エンコーダーと MIDI」）。ホストからのメッセージは読み捨てる。
- キーボードの LED（Caps Lock など）の出力レポートは `g_stkey.host_leds` に記録する。

## 動作

| 部分 | 今の動作 |
|---|---|
| キー（38 個） | キーマップに従って送る（下の「キーマップ」） |
| スティック | 9 方向に分け、キーマップのスティックの表のキーとして送る（下の「スティック」） |
| エンコーダー | 回すと MIDI の Control Change を送り、押すと左右の CC を切り替える（下の「エンコーダーと MIDI」）。押し込みはキースキャンで読む（`g_keyscan.enc_sw`） |
| RGB LED | 起動時に 8 個すべてを約 1 秒でふわっと点けて消す（スティックの中心を測っている間）。そのあとは各エンコーダーの下の、選んでいる側の LED を点ける。USB のサスペンド中は消灯 |
| USER_LED（D43、PB12） | Caps Lock（ホストが Caps Lock をオンにしている間点灯。USB がつながっていないときとサスペンド中は消灯）、5Hz の点滅 = HSE / クロックの異常、点灯 = Error_Handler |

## 起動

1. ブートローダーがアプリを確かめ、VTOR と MSP を設定して 0x08008000 の Reset_Handler に移る（`SystemInit()` も VTOR を 0x08008000 にする）。
2. 24MHz の HSE（SG-310SCF、バイパス）を起動し、HSI16 を基準に周波数を測ってから PLL で 170MHz にする。HSE がおかしいときは HSI16 のまま動き、RGB LED は使わない（TIM8 が 170MHz である必要があるため）。動作中に HSE が止まると CSS で HSI16 に切り替わる。
3. USB（HSI48 を CRS で USB SOF に同期）、スティック（ADC2 + DMA）、RGB LED（TIM8 + DMA）、エンコーダー（TIM7 4kHz）の順に初期化する。

ドライバーは `STKEY_Bringup` で実機確認したものを移し、立ち上げ確認用のテスト動作とログを除いて、ほかのモジュールから使う関数を足した。

## キーマップ

C4NDY STK と同じ形にしてあり、Confiseur の TOML（`layouts_STK.toml`）と同じ並びで持つ。

- 各キーは「キーコード + 修飾キーのビット」の 2 バイト。修飾キーのビットは `Null` と組み合わせて修飾キーだけを送るのにも使う。
- レイアウトは 2 つ（1 = QWERTY、2 = STK の別配列）。それぞれに、キー（4 行 × 10 列）とスティック（2 本 × 9 方向）の normal 層と upper 層の表がある。スティックの upper 層は STK にはない（STKEY だけ）。
- Upper（0xFC）を押している間は、キーもスティックも upper 層になる。normal 層で Upper のキー（スティックの方向も）は、upper 層でも Upper のまま。押している間は MIDI でも知らせる（下の「Upper の CC」）。
- キーの割り当ては押したときに決まり、離すまで変わらない。Upper を先に離しても、レイアウトを切り替えても、押したままのキーが残ったり途中で切れたりしない。
- Layout（0xFE）を押すとレイアウト 1 / 2 を切り替え、そのレイアウトを Flash に保存する。次の起動もそのレイアウトで始まる。
- Reset（0xF7）を離すと 0.1 秒後に再起動する。
- 同時に送れるキーは 6 つまで（ブートプロトコル）。7 つ以上のときは 6 枠すべてを ErrorRollOver（0x01）にする。修飾キーは数に入らない。
- STK のマウス（0xF0〜0xF2）とオーディオ（0xF8〜0xFB、0xFD）のキーは何もしない。

初期値は STK と同じで、4 行目だけ STKEY のスイッチの位置に合わせた（5・6 列目にはスイッチがない）。

| レイアウト 1 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 行目 | Q | W | E | R | T | Y | U | I | O | P |
| 2 行目 | A | S | D | F | G | H | J | K | L | ; |
| 3 行目 | Z | X | C | V | B | N | M | , | . | / |
| 4 行目 | Upper | GUI | Alt | Ctrl | | | ← | ↓ | ↑ | → |
| upper 1 行目 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 0 |
| upper 2 行目 | ' | ` | | GUI | | | [ | ] | - | = |
| upper 3 行目 | | CapsLock | | | | | | , | . | \ |
| upper 4 行目 | | | Layout | Ctrl | | | | | | Reset |

| レイアウト 2 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 行目 | ' | , | O | U | Y | F | G | C | R | L |
| 2 行目 | P | I | E | A | . | D | S | T | H | Z |
| 3 行目 | J | Q | ; | K | X | B | M | W | N | V |
| 4 行目 | Upper | GUI | Alt | Ctrl | | | ← | ↓ | ↑ | → |
| upper 1 行目 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 0 |
| upper 2 行目 | ' | , | | GUI | . | | [ | ] | / | - |
| upper 3 行目 | | CapsLock | | | | | = | | | \ |
| upper 4 行目 | | | Layout | Ctrl | | | | | | Reset |

スティック（両レイアウト共通、斜めは空き）: 左は 上 = Tab、左 = BS、右 = Upper、下 = Enter（STK の上と右を入れ替えた）。右は 上 = Esc、左 = 右 Shift、右 = Space、下 = 右 Ctrl（STK は 上 = 右 Shift、左 = Delete、下 = Esc）。upper 層の初期値は normal 層と同じなので、変えるまでは Upper を押していても同じキーを送る。

## スティック

- 軸の向きは実機で測った（最終の取り付け向き、左右とも同じ）。上に倒すと Y が増え、右に倒すと X が減る。
- 起動から 1 秒の最後の 64 回（0.936〜1 秒）の平均を中心にする。その間 RGB LED がふわっと点いて消えるので、それが終わるまでスティックに触らないこと。中心が決まるまでスティックの入力は出ない。
- 判定は C4NDY STK と同じ。中心から 2048 カウントの 0.90 より遠くに倒したときだけ方向を出し、角度で 9 方向に分ける（右から反時計回りに、右 ±20°、右上 25〜65°、上 70〜110°、左上 115〜155°、左 160〜200°、左下 -155〜-115°、下 -100〜-80°、右下 -65〜-25°）。区間の間は方向なし。左右だけは STK（±10°）より広くした。
- STKEY で足したこと: 一度入った方向は 0.85 まで戻すまで切れない。新しい方向（と方向なし）は 10ms 続いてから採る。素早く倒すときに途中の方向のキーが出ないようにするため。
- 各方向はキー 1 つと同じに扱い、Upper を押している間に倒すと upper 層のキーを送る。割り当ては倒したときに決まるので、倒したまま Upper を押したり離したりしても変わらない。左スティックの右（Upper）を倒している間は、キーと右スティックが upper 層になる。
- STK にあった、スティックを戻したあとキー入力をしばらく無視する処理（countReturnNeutral）は入れていない。
- 値は `Core/Src/stick_input.c` の先頭にある。

## エンコーダーと MIDI

各エンコーダーの下に LED が 2 つ（左・右）あり、それぞれに Control Change の番号が付いている（`Core/Src/encoder_midi.c`）。番号と MIDI チャンネルは設定で変えられ、Flash に保存する（設定用 HID の 0xFD、STKEY Configurator の「Encoder MIDI」）。初期値は次のとおり。

| | ENC1 | ENC2 | ENC3 | ENC4 |
|---|---|---|---|---|
| 左（LED） | CC16（ICLED1） | CC17（ICLED3） | CC18（ICLED5） | CC19（ICLED7） |
| 右（LED） | CC20（ICLED2） | CC21（ICLED4） | CC22（ICLED6） | CC23（ICLED8） |

- MIDI チャンネルはすべてのエンコーダーで共通で、初期値は 1。チャンネルと CC の番号はレイアウト 1 / 2 で共通。
- 起動時はすべて左。エンコーダーを押すたびに左右が入れ替わり、選んでいる側の LED だけが点く。左右の選択は保存しない。
- 1 クリックで選んでいる側の値を 1 変え（時計回りで増える）、0〜127 に収めて Control Change で送る。値が変わらないとき（端）は送らない。
- 出し方は、エンコーダーの左右ごとに、絶対値（上の動き。初期値）か、3 種類の相対値から選べる（設定。0xFD、STKEY Configurator の「Encoder MIDI」）。相対値では、値の代わりに 1ms の間に回したクリック数 n（±63 まで、時計回りが正）を送る。その側の絶対値は変えない。

  | 出し方 | 値 | +1 | −1 |
  |---|---|---|---|
  | 絶対値 | 0〜127 の値 | （値 + 1） | （値 − 1） |
  | 相対値 Binary offset | 64 + n | 65 | 63 |
  | 相対値 Two's complement | n（負なら 128 + n） | 1 | 127 |
  | 相対値 Sign magnitude | n（負なら 64 + \|n\|） | 1 | 65 |
- 値は起動時 64（0〜127 の中央。起動時には何も送らない）。左右それぞれ値を覚えていて、切り替えて戻るとその値から続く。保存はしない。
- LED の色は設定の normal の色と明るさ（今のレイアウトのもの）。USB のサスペンド中は消す。
- 選んでいる側の LED の光り方で、その側の出し方が分かる。
  - 絶対値: 色で値を表す。値 0 で shift の色（STKEY に shift の層はないので、この色を値 0 の色に使う。初期値は青 0x0040FF）、127 で normal の色になり、その間は値に比例して混ぜる。明るさは設定のまま。
  - 相対値: normal の色で点け、1 クリックごとに 40ms 消す。次に消すまでは 40ms 以上点けておくので、続けて回すと 1 秒に約 12 回の一定の速さで点滅する。
- 起動時は、8 個すべてを同じ色で 0.5 秒かけて明るくし、0.5 秒かけて消す（明るさの変化は 2 乗のカーブ）。スティックの中心が決まってから、上の表示に移る。

### Upper の CC

Upper のキーを押したら値 127、離したら値 0 の Control Change を、エンコーダーと同じ MIDI チャンネルで送る。ホスト（DAW、MIDI モニター、Web MIDI など）で、Upper を押しているかどうかが分かる。Android でも USB MIDI として受け取れる。

- CC の番号の初期値は 80（汎用コントローラー 5、スイッチ用）。番号と、送るかどうかは設定で変えられ、Flash に保存する（0xFD、STKEY Configurator の「Encoder MIDI」の Upper の行）。
- Upper のキーを 2 つ同時に押したときは、1 つ目を押したときに 127、両方を離したときに 0 を送る。
- MIDI が使えずに送れなかったときは、次の 1ms でもう一度送る。

## 設定

設定用 HID（32 バイト、レポート ID なし）で C4NDY STK と同じコマンドを受ける（`Core/Src/config_hid.c`）。

| `report[0]` | `report[1]` | 内容 | 返事 |
|---|---|---|---|
| 0xF0〜0xF3 | 0x00 | 今のレイアウトの normal 層の行 0〜3 を読む | 行 |
| 0xF0〜0xF3 | 0x01 / 0x09 | レイアウト 1 / 2 の normal 層の行を書く | なし |
| 0xF0〜0xF3 | 0x02 / 0x0A | upper 層の行を書く | なし |
| 0xF0〜0xF1 | 0x03 / 0x0B | スティック 0（左）/ 1（右）の 9 方向を書く | なし |
| 0xF0〜0xF2 | 0x04 / 0x0C | LED の色 normal / upper / shift（R, G, B）を書く | なし |
| 0xF0 | 0x05 / 0x0D | LED の明るさ（0〜255）を書く | なし |
| 0xF0〜0xF1 | 0x06 / 0x0E | スティック 0（左）/ 1（右）の upper 層の 9 方向を書く（STKEY だけ、0.9.6 以降） | なし |
| | 0x11〜0x16 / 0x19〜0x1E | 上の 0x01〜0x06 / 0x09〜0x0E の読み出し | 値 |
| 0xF5 | | すべてを Flash に保存 | `[1]` = 0xF5、`[2]` = 0x01（失敗は 0x00） |
| 0xF6 | | 0.1 秒後に再起動 | `[1]` = 0xF6、`[2]` = 0x01 |
| 0xF7 | R, G, B | LED の色の確認（何もしない） | なし |
| 0xF8 | 明るさ | 今のレイアウトの LED の明るさ | なし |
| 0xF9 | | 初期値に戻して保存 | `[1]` = 0xF9、`[2]` = 0x01 |
| 0xFA | `'U'`, `'F'`, `'2'` | 0.1 秒後に UF2 モードで再起動（STKEY だけ） | `[1]` = 0xFA、`[2]` = 0x01 |
| 0xFB | | スティックの位置を読む（STKEY だけ） | 下を参照 |
| 0xFC | | ファームウェアのバージョンと起動の理由を読む（STKEY だけ） | `[1]` = 0xFC、`[2..3]` = `STKEY_FW_BCD`（リトルエンディアン）、`[4]` = `reset_flags`、`[5..8]` = `boot_count`（uint32、リトルエンディアン） |
| 0xFD | 0x00 | エンコーダーと Upper の MIDI の設定を読む（STKEY だけ） | `[1]` = 0xFD、`[2..21]` は下を参照 |
| 0xFD | 0x01、チャンネル、CC × 8、Upper の CC、0x01、出し方 × 8、0x01 | エンコーダーと Upper の MIDI の設定を書く（STKEY だけ） | なし |

- 書き込みは `report[2 + 2 × 列]` = キーコード、`report[3 + 2 × 列]` = 修飾キーのビット。返事は `[0]` から同じ並び。
- スティックの upper 層（0x06 / 0x0E / 0x16 / 0x1E）には、0.9.5 以前のファームウェアは答えない。行の返事にはどのコマンドへの返事かの印がないので、先に 0xFC でバージョンを確かめてから読む。Confiseur はこの層を読み書きしないので、Confiseur でスティックのキーを変えても upper 層は前のまま残る。
- 書き込みはすぐ効くが、0xF5 で保存しないと再起動で消える。0xF5 は今のレイアウトも保存する。
- エンコーダーの LED には、今のレイアウトの normal の色と明るさ、絶対値の側では shift の色（値 0 の色）も使う（0xF8 もすぐ反映される）。upper の色は保存と読み書きだけ。初期値は normal が白、shift が青（0x0040FF）、明るさ 50%（0x80）。
- 保存先は 0x0807B000〜0x0807EFFF（16KB）。1 回の保存で 520 バイトのレコード（バージョン 5）を次の空きに書き、起動時は CRC が正しい最後のレコードを使う（なければ初期値）。31 回で一杯になると 16KB を消して先頭から書く（このときだけ約 0.2 秒止まる）。ブートローダーと `jlink/flash.ps1` はこの領域を消さない。
- 0.9.2 以前のファームウェアが書いたレコード（バージョン 1、440 バイト）しかないときは、その最後のものを読み、MIDI の設定は初期値にする（`settings_source` = 2）。バージョン 5 のレコードがない領域に最初に保存するときは、16KB を消してから書くので、長さの違う古いレコードとは混ざらない。
- 0.9.3〜0.9.5 が書いたレコード（バージョン 2〜4、どれも 448 バイト）しかないときは、その最後のものを読む（`settings_source` = 3）。足りない設定（バージョン 2 では Upper の CC と出し方、バージョン 3 では出し方）だけ初期値にし、次の保存からバージョン 5 で書く。出し方は左右ごとに 2 ビットで、Upper の CC のあとの 2 バイトに入る。
- バージョン 1〜4 のレコードを読んだときは、スティックの upper 層に normal 層と同じキーを入れる（更新の前と同じ動きになる）。0.9.5 以前のファームウェアに戻すと、バージョン 5 のレコードは読めないので初期値で始まる。
- 0xFA は STKEY Configurator 用。`report[1..3]` が `'U'`, `'F'`, `'2'` のときだけ、TAMP のバックアップレジスター 0 に `0x32465542`（"BUF2"）を書いて再起動する。ブートローダーはこの値を見つけると 0 に戻して UF2 モードに入る（`../STKEY_Boot/README.md`）。保存していない設定は消える。
- 0xFB は STKEY Configurator の入力テスト用。返事は `[1]` = 0xFB、`[2]` の bit0 = 中心を測り終えた、`[3]` = 今のレイアウト（0 / 1）。左スティックは `[4]` から、右スティックは `[9]` から、x・y（int16、リトルエンディアン）と方向（0〜8、4 = なし。`g_stkey.stick_dir` と同じ）が並ぶ。x・y は中心からの ADC のカウントで、右と上が正。中心を測るまでは 0。`[14..21]` は J1 X、J1 Y、J2 X、J2 Y の生の値（uint16、リトルエンディアン）。`[22]` は bit n = ENC(n+1) が右を選んでいる（`g_stkey.enc_side`）、`[23..26]` は ENC1〜4 の `g_enc.position` の下位バイト（起動からのクリック数で、一周する）。Configurator は、この値が変わったエンコーダーの CC の欄を光らせる。0.9.2 以前は `[22..26]` が 0。`[27]` の bit0 = Upper のキーを押している（Configurator は Upper の CC の欄を光らせる。0.9.3 以前は 0）。
- 0xFD はエンコーダーの MIDI の設定（レイアウト 1 / 2 で共通）。書き込みと読み込みの返事は同じ並びで、`[2]` = チャンネル（0〜15 = 1〜16）、`[3..6]` = ENC1〜4 の左の CC の番号、`[7..10]` = ENC1〜4 の右の CC の番号（0〜127）、`[11]` = Upper の CC（bit 0〜6 = 番号、bit 7 = 送らない）、`[12]` = 0x01（`[11]` が有効）。書き込みはすぐ効き、0xF5 で保存する。範囲の外の値は下の 4 ビット / 7 ビットだけを使う。`[12]` が 0x01 でない書き込みでは Upper の CC を変えない（0.9.3 は `[11]`・`[12]` を持たず、読み込みの返事では 0 を返す）。`[13..16]` = ENC1〜4 の左の出し方、`[17..20]` = ENC1〜4 の右の出し方（0 = 絶対値、1 = 相対値 Binary offset、2 = 相対値 Two's complement、3 = 相対値 Sign magnitude）、`[21]` = 0x01（`[13..20]` が有効）。`[21]` が 0x01 でない書き込みでは出し方を変えず、4 以上の値は無視する（0.9.4 以前は `[13..21]` が 0）。
- Layout キーでの保存は、最後に保存したキーマップのままレイアウトだけを変えて書く（0xF5 していない書き込みは保存しない）。

## `g_stkey`（状態）

`.\jlink\status.ps1 [Debug|Release]` で、実行中のターゲットを止めずに `g_stkey`、`g_keyscan`、`g_sticks`、`g_enc`、`g_leds` と VTOR を読み出す。引数はターゲットに書いたビルド（シンボルのアドレスを ELF から取る）。

| 項目 | 内容 |
|---|---|
| `magic` | `0x4D4B5453`（"STKM"） |
| `fw_version` | `STKEY_FW_BCD` |
| `error` | 0 = 正常、1 = HSE が起動しない、2 = HSE の測定がタイムアウト、3 = HSE の周波数が範囲外、4 = PLL の設定に失敗、5 = 動作中に HSE が止まった |
| `hse_ready` / `hse_measured_hz` | HSE の起動 / 測った周波数 |
| `sysclk_source` / `sysclk_hz` | 3 = PLL / SYSCLK |
| `css_detected` | CSS が働いた |
| `init_ok` | 初期化できたもの。bit0 USB、bit1 スティック、bit2 RGB LED、bit3 エンコーダー |
| `usb_mounted` / `usb_suspended` / `usb_mount_count` | USB の状態 |
| `host_leds` | キーボードの LED の出力レポート（bit1 = Caps Lock） |
| `keys_sent` | キーを 1 つ以上含むレポートを送った回数 |
| `config_reports` / `config_last_cmd` | 設定用 HID で受け取ったレポートの数 / 最後のレポートの先頭 2 バイト（`report[0] << 8 \| report[1]`） |
| `keymap_layout` | 今のレイアウト（0 = レイアウト 1、1 = レイアウト 2） |
| `upper_holders` | 押されている Upper キーの数（1 以上で upper 層） |
| `stick_dir` | 左 / 右スティックの方向（0 左上、1 上、2 右上、3 左、4 なし、5 右、6 左下、7 下、8 右下） |
| `settings_source` | 0 = 初期値、1 = Flash から読んだ、2 = 0.9.2 以前のレコード（バージョン 1）から読んだ、3 = 0.9.3〜0.9.5 のレコード（バージョン 2〜4）から読んだ |
| `settings_seq` / `settings_saves` / `settings_errors` | 最後に保存したレコードの番号 / 起動後に保存した回数 / 消去・書き込み・照合の失敗 |
| `enc_side` | エンコーダーの選んでいる側（bit n = ENC(n+1) が右） |
| `cc_value` | 左側 / 右側の CC の値（バイト n = ENC(n+1)） |
| `midi_sent` | 送った Control Change の数 |
| `reset_flags` | 起動時の RCC_CSR のリセットフラグ（bit 31〜24 を右に 24 ずらした値）。bit2 = NRST ピン（ほかのリセットでも立つ）、bit3 = 電源投入または電圧低下（BOR）、bit4 = ソフトウェア、bit5 = IWDG、bit6 = WWDG、bit7 = 低電力。読んだあとフラグは消す |
| `boot_count` | 電源投入からの起動回数（TAMP のバックアップレジスター 1）。リセットでは消えず、電源が切れると 0 に戻るので、1 = 電源投入後の最初の起動。BOR が立っていて 2 以上なら、電源が切れきらずに電圧が下がってリセットした（電圧低下）と考えられる |

RTT（チャネル 0）には起動時の状態を出す。

## ビルド

`STKEY_Bringup`、`STKEY_Boot` と同じツール（STM32CubeIDE 2.1.1 同梱の GNU Tools for STM32 と Ninja、CMake 3.22 以上、Python 3）を使う。
いつもブートローダー用（0x08008000 から 460KB）にリンクし、`.elf`、`.hex`、`.bin` と一緒に `.uf2` を作る（`../tools/bin2uf2.py`）。

```powershell
cmake --preset Release
cmake --build --preset Release
```

## 構成

| パス | 内容 |
|---|---|
| `Core/Src/main.c` | クロック（HSE の確認、170MHz、CSS）、初期化、メインループ、`g_stkey` |
| `Core/Src/keyboard.c` | キーマップとレイヤーを当てて HID キーボードのレポートを作る |
| `Core/Src/keymap.c`、`Core/Inc/keymap.h` | キーコード、キーマップの初期値と今のキーマップ |
| `Core/Src/config_hid.c` | 設定用 HID のコマンド（Confiseur の通信仕様） |
| `Core/Src/settings.c` | 設定の Flash 保存（0x0807B000〜） |
| `Core/Src/usb_device.c` | USB の初期化、キーボード・設定用 HID・MIDI の送信、TinyUSB のコールバック |
| `Core/Src/usb_descriptors.c` | USB ディスクリプタ |
| `Core/Src/keyscan.c` | キーマトリクス（74HC164 + 74HC165 ×3）、エンコーダーの押し込み |
| `Core/Src/sticks.c` | スティック（ADC2 + DMA） |
| `Core/Src/stick_input.c` | スティックの値から 9 方向を判定する |
| `Core/Src/rgb_led.c` | RGB LED（ICLED ×8、TIM8_CH1 + DMA） |
| `Core/Src/encoder.c` | エンコーダー（TIM7 4kHz で読む） |
| `Core/Src/encoder_midi.c` | エンコーダーの Control Change と、その下の RGB LED |
| `Core/Inc/tusb_config.h` | TinyUSB の設定 |
| `Drivers/`、`Core/Startup/`、`Core/Src/system_stm32g4xx.c`、`Core/Src/SEGGER_RTT*.c` | `STKEY_Bringup` からコピー |
| `tinyusb/` | TinyUSB 0.21.0（git submodule） |
| `STM32G474CETX_APP.ld` | Flash 0x08008000 から 460KB と RAM 128KB（`../STKEY_Boot/Core/Inc/boot_config.h` と合わせる） |
| `jlink/` | J-Link 用の書き込み・状態読み出しスクリプト |
