<img src="logo.png" alt="AutoFishing" width="128" align="right">

# AutoFishing (LeviLamina Client)

[English README](README.md)

**Minecraft: Bedrock Edition 1.26.60.5** + **LeviLamina Client (26.60.x)** 用の軽量な自動釣りクライアントMODです。魚が掛かった瞬間に竿を上げて、自動で投げ直します。待ち時間は毎回ランダムで、人の操作に近いばらつきを持たせています。

---

## 対応環境

- **Minecraft: Bedrock Edition**：`1.26.60.5`（Windows x64 / GDK）
- **LeviLamina Client**：`26.60.x`
- **ワールド**：ソロ・LAN・サーバー
  - ソロでは、ゲーム内部のサーバー側のウキの状態を直接読みます（正確）
  - サーバーでは、サーバーから届く「魚が掛かった」合図（`FishhookHooktime`）で判定します

> **注意：** 公開サーバーの多くは自動化を禁止しています。マルチプレイで使う前に、サーバーのルールを確認するか、サーバー主に確認してください。

---

## 使い方

1. 釣り竿をメインハンドに持ち、最初の1投は手動で投げる
2. **右Shift** でオン。アタリのたびに竿を上げて、自動で投げ直す
3. もう一度 **右Shift** でオフ

チャットやメニューを開いているときはキーに反応しません。状態はチャットに表示されます。

竿は、ゲーム内部のマウス入力の入口に右クリックを入れて操作します。ゲーム画面が後ろにあっても動きます。インベントリ・チャット・メニューを開いている間はクリックしません（その間のアタリは逃します）。

> **別のウィンドウを使いながら釣るとき**：ゲームの設定で、フォーカスが外れたときに一時停止メニューを出す設定（`options.txt` の `pause_menu_on_focus_lost`）を**オフ**にしてください。オンのままだと、ゲーム画面から離れた瞬間に一時停止メニューが開き、釣りが止まります。

### 自動で止まる条件
- 釣り竿をメインハンドから外したとき
- 竿の残り耐久が `minDurability` 以下になったとき
- ワールドを抜けたとき

`watchdogTicks`（標準で約90秒）の間アタリがなければ、一度竿を上げて投げ直します。

---

## 設定

`mods/AutoFishing/config/config.ini`（初回起動時に自動生成。変更後はゲームを再起動）。20 tick = 1秒。

| キー | 既定値 | 説明 |
|---|---|---|
| `toggleKey` | `RShift` | オン・オフのキー。`A`〜`Z`、`0`〜`9`、`F1`〜`F24`、`RShift`/`LShift`/`RCtrl`/`LCtrl`/`RAlt`、`Insert`/`Home`/`End`/`PageUp`/`PageDown`/`Delete`/`Pause`、`0xNN` |
| `reelDelayMin` / `reelDelayMax` | `3` / `9` | アタリから竿を上げるまでの待ち（毎回ランダム）。魚が掛かっているのは15〜30 tickだけなので、最大は12以下推奨 |
| `recastDelayMin` / `recastDelayMax` | `10` / `30` | 竿を上げてから投げ直すまでの待ち（毎回ランダム） |
| `minDurability` | `8` | 残り耐久がこれ以下で停止 |
| `watchdogTicks` | `1800` | この間アタリがなければ投げ直す（+0〜25%ランダム） |
| `serverDetect` | `true` | ソロのとき、ゲーム内部のサーバー側のウキの状態を読む |
| `chatMessages` | `true` | 状態をチャットに表示 |
| `debugLog` | `false` | ウキの合図・アタリ・実際の待ち時間をログに出す |
| `inputMode` | `inject` | `inject`：ゲーム内部のマウス入力に右クリックを入れる（後ろにあっても動く）。`mouse`：Windows 経由で右クリックを送る（ゲーム画面が前面のときだけ）。`gamemode`：内部処理を直接呼ぶ（サーバーに通知されないのでソロでも失敗する。調査用） |

待ち時間は2回引いた乱数の平均を使うので、範囲の真ん中あたりが多く、たまに速い反応や遅い反応が混ざります。

---

## 仕組み

| フック | 役割 |
|---|---|
| `ClientNetworkHandler::handle(ActorEventPacket)` | サーバーでのアタリ検知。自分のウキへの `FishhookHooktime`（13） |
| `FishingHook::postNormalTick` | ソロでのアタリ検知。内部サーバーの `mTimeUntilNibble > 0` |
| `LocalPlayer::normalTick` | キーの読み取りと、待ち → 竿を上げる → 投げ直す の状態管理 |
| `Mouse::_instance()` → `MouseDevice::feed`（呼び出しのみ） | 右クリックの入力。本物のマウス入力と同じ入口なので、サーバーへの通知も通常どおり送られる |

1.26.60 で確認したウキの合図：`FishhookTease`（14）＝待っている間のランダムなつつき、`FishhookFishpos`（12）＝魚が寄ってくる途中、`FishhookHooktime`（13）＝掛かった（釣れる時間が始まる）。

---

## インストール

### Lip（LeviMC）
```bash
lip install github.com/sh-ayu/AutoFishing
```

### 手動
1. Minecraft Bedrock `1.26.60.5` に **LeviLamina Client**（`26.60.x`）を入れる（LeviLauncher など）
2. GitHub Releases から `AutoFishing-client-windows-x64.zip` をダウンロード
3. Minecraft を閉じて、`AutoFishing` フォルダをインスタンスの `mods/` に展開
   ```text
   <Instance>/mods/AutoFishing/
     ├── AutoFishing.dll
     ├── manifest.json
     └── LICENSE
   ```
4. Minecraft を起動

---

## ビルド

### 必要なもの
- Windows x64、[xmake](https://xmake.io/) 3.0+、LLVM `clang-cl`、Visual Studio Build Tools（MSVC）
- xmake の `levilamina` クライアントパッケージ（`--ll_sdk=package`）、またはローカルの LeviLamina ヘッダー（`--ll_src=<path>`）と `sdk/LeviLamina.lib`（`--ll_sdk=fallback`、既定）

### ビルド
```powershell
xmake f -p windows -a x64 -m release --ll_sdk=fallback -y
xmake build AutoFishing
```

完成したMODは `bin/AutoFishing/` に出力されます。

---

## ライセンス

**MIT License** です。詳しくは [LICENSE](LICENSE) を見てください。
