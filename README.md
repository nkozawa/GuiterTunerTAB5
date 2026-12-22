# GuiterTunerTAB5

**M5Stack Tab5** の内蔵マイクと 5インチ高解像度タッチディスプレイ（1280×720）を活用した、ギター・ベース・ウクレレ（通常 High-G / Low-G）対応のクロマチック＆楽器別チューナーです。

## スクリーンショット（M5Stack Tab5 実機画面キャプチャ）

### ギター標準チューニング（In-Tune）
![Guitar Standard Mode - In Tune](docs/images/guitar_in_tune.png)

### ウクレレ Low-G モード（Flat）
![Ukulele Low-G Mode - Flat](docs/images/ukulele_low_g.png)

### クロマチックモード（Sharp）
![Chromatic Mode - Sharp](docs/images/chromatic_sharp.png)

## 主な特徴

- **対応楽器・モード**
  - **Chromatic**: 全12音階の自動検出
  - **Guitar (Standard)**: 6弦 E2 / 5弦 A2 / 4弦 D3 / 3弦 G3 / 2弦 B3 / 1弦 E4
  - **Bass (4-String)**: 4弦 E1 / 3弦 A1 / 2弦 D2 / 1弦 G2
  - **Ukulele (High-G)**: 4弦 G4 / 3弦 C4 / 2弦 E4 / 1弦 A4
  - **Ukulele (Low-G)**: 4弦 G3 / 3弦 C4 / 2弦 E4 / 1弦 A4
- **高精度ピッチ検出エンジン（MPM / NSDF）**
  - FFT 高速化による McLeod Pitch Method（正規化二乗差分関数 + 放物線補間）を採用。
  - ベースの低音域（E1 ≈ 41.2 Hz、倍音が強い波形）からウクレレの高音域（A4 = 440 Hz 以上）まで安定して高精度に検出します。
  - 3点メディアンフィルタ + 適応平滑化により、弦を弾いた直後の過渡ノイズを抑えつつ素早いレスポンスを実現しています。
- **Modern Dark 1280×720 タッチUI**
  - PSRAM 活用の `M5Canvas` ダブルバッファ描画によるフリッカーレスなアナログ針メーター。
  - 大きな音名・オクターブ・セント偏差・検出/目標周波数・リアルタイムマイク入力レベルバー。
  - **基準ピッチ変更**: A4 = 430〜450 Hz（デフォルト 440 Hz）を画面上部から 1 Hz 単位で変更可能。
  - **弦ロック機能**: 各弦カードをタップして特定の弦にロック（大幅な張り替え時などに便利）。再タップまたは `UNLOCK` で自動判定に復帰。
  - **マイク感度（ノイズゲート）切替**: `SENS HI / MID / LO`（-56 / -50 / -42 dBFS）を環境に合わせて切替可能。
  - **画面 180° 回転**: USB-C ケーブルの向きや設置方法に合わせてワンタップで上下反転。

## 対応ハードウェア

- **M5Stack Tab5**（ESP32-P4 / ES7210 デュアルマイク）
  - 初期ハードウェア（ILI9881C + GT911）および後継リビジョン（ST7123 / ST7121）の両方に対応できるよう、最新の `M5Unified` / `M5GFX` を使用しています。

## 開発環境・ビルド手順

### 必要なツール

- [PlatformIO](https://platformio.org/)（VS Code 拡張機能または PlatformIO Core CLI）

### ビルド＆書き込み

1. リポジトリをクローンします。
   ```bash
   git clone https://github.com/<your-username>/GuiterTunerTAB5.git
   cd GuiterTunerTAB5
   ```
2. M5Stack Tab5 を USB-C で PC に接続し、ビルド＆書き込みを実行します。
   ```bash
   pio run -e m5stack-tab5 -t upload
   ```
3. シリアルモニタで動作確認する場合：
   ```bash
   pio device monitor -b 115200
   ```

> **補足 (`platformio.ini`)**:  
> ESP32-P4 向けに `pioarduino/platform-espressif32` の安定版リリース（`releases/download/stable/platform-espressif32.zip`）を指定しています。

### ホスト上でのユニットテスト（DSP・音律ロジック）

ピッチ検出エンジン（`PitchDetector`）と音律・プリセット判定（`TunerMusic`）は標準 C++17 でハードウェア非依存に分離されており、PC 上で直接テストできます。

```bash
# clang++ / g++ で直接実行
clang++ -std=c++17 -O2 -Iinclude src/TunerMusic.cpp src/PitchDetector.cpp test/test_tuner_core.cpp -o test_tuner_core && ./test_tuner_core

# または PlatformIO native 環境で実行
pio test -e native
```

## プロジェクト構成

```text
GuiterTunerTAB5/
├── platformio.ini          # PlatformIO 設定 (ESP32-P4 / native)
├── include/
│   ├── TunerConfig.h       # オーディオ・DSP・カラーパレット定数
│   ├── TunerMusic.h        # 楽器プリセット（Guitar/Bass/Uke High-G & Low-G）と音律計算
│   ├── PitchDetector.h     # FFT高速化 MPM ピッチ検出エンジン & 時間平滑化トラッカー
│   └── TunerUI.h           # 1280x720 Modern Dark タッチUI
├── src/
│   ├── main.cpp            # M5Unified 初期化、FreeRTOS 音声解析タスク、UI メインループ
│   ├── TunerMusic.cpp
│   ├── PitchDetector.cpp
│   └── TunerUI.cpp
└── test/
    └── test_tuner_core.cpp # ピッチ精度・倍音耐性・楽器判定のユニットテスト
```

## ライセンス

MIT License — 詳細は [LICENSE](LICENSE) を参照してください。
