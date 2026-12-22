# GuiterTunerTAB5

**English** | **[日本語](#日本語)**

A chromatic and instrument-specific tuner for **M5Stack Tab5**, built around its onboard dual microphones and 5-inch 1280×720 IPS touchscreen. Supports Guitar, Bass, Ukulele (Standard High-G & Low-G), and Chromatic tuning with a high-contrast Modern Dark UI.

---

## Screenshots (Captured Directly from M5Stack Tab5)

### Guitar Standard Mode (In Tune)
![Guitar Standard Mode - In Tune](docs/images/guitar_in_tune.png)

### Ukulele Low-G Mode (Flat)
![Ukulele Low-G Mode - Flat](docs/images/ukulele_low_g.png)

### Chromatic Mode (Sharp)
![Chromatic Mode - Sharp](docs/images/chromatic_sharp.png)

---

<a id="english"></a>
## English

### Features

- **Supported Instruments & Modes**
  - **Chromatic**: Automatic detection across all 12 semitones with a live 12-note indicator grid.
  - **Guitar (Standard)**: 6:E2 / 5:A2 / 4:D3 / 3:G3 / 2:B3 / 1:E4
  - **Bass (4-String)**: 4:E1 / 3:A1 / 2:D2 / 1:G2
  - **Ukulele (High-G)**: 4:G4 / 3:C4 / 2:E4 / 1:A4
  - **Ukulele (Low-G)**: 4:G3 / 3:C4 / 2:E4 / 1:A4
- **High-Precision Pitch Detection (MPM / NSDF)**
  - FFT-accelerated McLeod Pitch Method (Normalized Square Difference Function with parabolic interpolation) running on Core 1 at 62.5 Hz.
  - Accurately tracks everything from bass fundamentals with strong overtones (E1 ≈ 41.2 Hz) up through ukulele high strings (A4 = 440 Hz and above).
  - Adaptive temporal smoothing and glitch rejection deliver snappy peg tracking without jitter.
- **Responsive Modern Dark Touch UI (1280×720 Landscape)**
  - Region-cached PSRAM `M5Canvas` rendering (~50 FPS) with an anti-aliased damped analog needle meter.
  - Large note/octave medallion, cent deviation, detected & target frequencies, and a 48-segment real-time mic input level meter with peak hold.
  - **Adjustable Reference Pitch**: A4 = 430–450 Hz (default 440 Hz) in 1 Hz steps.
  - **String Lock**: Tap any string card to lock onto that string (handy during restringing or major retuning); tap again or tap `UNLOCK` to return to automatic detection.
  - **Mic Sensitivity (Noise Gate)**: Cycle `SENS HI / MID / LO` (-56 / -50 / -42 dBFS) to match quiet practice rooms or noisy stages.
  - **180° Screen Flip**: One-tap landscape flip (`180`) to match your USB-C cable orientation or music stand placement.

### Supported Hardware

- **M5Stack Tab5** (ESP32-P4, ES7210 dual microphone ADC, 5-inch 1280×720 MIPI-DSI touchscreen)
  - Uses the latest `M5Unified` and `M5GFX` libraries for automatic support of both early hardware (`ILI9881C + GT911`) and later revisions (`ST7123` / `ST7121`).

### Build & Upload (PlatformIO)

#### Prerequisites

- [PlatformIO](https://platformio.org/) (VS Code extension or PlatformIO Core CLI)

#### Steps

1. Clone the repository:
   ```bash
   git clone https://github.com/<your-username>/GuiterTunerTAB5.git
   cd GuiterTunerTAB5
   ```
2. Connect your M5Stack Tab5 via USB-C, then build and upload:
   ```bash
   pio run -e m5stack-tab5 -t upload
   ```
3. Optional: open the serial monitor:
   ```bash
   pio device monitor -b 115200
   ```

> **Note (`platformio.ini`)**:  
> Uses the `pioarduino/platform-espressif32` stable release (`releases/download/stable/platform-espressif32.zip`) with the `m5stack-tab5-p4` board definition.

### Host Unit Tests (DSP & Music Theory)

`PitchDetector` and `TunerMusic` are pure C++17 modules with no hardware dependencies and can be tested directly on your computer:

```bash
# Run directly with clang++ / g++
clang++ -std=c++17 -O2 -Iinclude src/TunerMusic.cpp src/PitchDetector.cpp test/test_tuner_core.cpp -o test_tuner_core && ./test_tuner_core

# Or via PlatformIO native environment
pio test -e native
```

### Project Structure

```text
GuiterTunerTAB5/
├── platformio.ini          # PlatformIO configuration (m5stack-tab5 / native)
├── docs/images/            # Live M5Stack Tab5 screenshots
├── include/
│   ├── TunerConfig.h       # Audio, DSP, layout, and color palette constants
│   ├── TunerMusic.h        # Instrument presets (Guitar/Bass/Uke High-G & Low-G) and tuning math
│   ├── PitchDetector.h     # FFT-accelerated MPM pitch detector & temporal pitch tracker
│   └── TunerUI.h           # 1280x720 Modern Dark touch UI
├── src/
│   ├── main.cpp            # M5Unified setup, Core 1 audio DSP task, Core 0 UI/touch loop
│   ├── TunerMusic.cpp
│   ├── PitchDetector.cpp
│   └── TunerUI.cpp
└── test/
    └── test_tuner_core.cpp # Pitch accuracy, harmonic robustness, and preset unit tests
```

---

<a id="日本語"></a>
## 日本語

### 主な特徴

- **対応楽器・モード**
  - **Chromatic**: 全12音階の自動検出（12音リアルタイムインジケーター付き）
  - **Guitar (Standard)**: 6弦 E2 / 5弦 A2 / 4弦 D3 / 3弦 G3 / 2弦 B3 / 1弦 E4
  - **Bass (4-String)**: 4弦 E1 / 3弦 A1 / 2弦 D2 / 1弦 G2
  - **Ukulele (High-G)**: 4弦 G4 / 3弦 C4 / 2弦 E4 / 1弦 A4
  - **Ukulele (Low-G)**: 4弦 G3 / 3弦 C4 / 2弦 E4 / 1弦 A4
- **高精度ピッチ検出エンジン（MPM / NSDF）**
  - FFT 高速化による McLeod Pitch Method（正規化二乗差分関数 + 放物線補間）を Core 1 上で 62.5 Hz 更新。
  - ベースの低音域（倍音が強い E1 ≈ 41.2 Hz）からウクレレの高音域（A4 = 440 Hz 以上）まで安定して高精度に検出します。
  - 適応平滑化と単発グリッチ除去により、弦を弾いた直後の過渡ノイズを抑えつつ素早い追従性を実現しています。
- **高レスポンス Modern Dark タッチUI（1280×720 横向き）**
  - 領域分割された PSRAM `M5Canvas` による部分更新描画（約 50 FPS）と、アンチエイリアス対応のアナログ針メーター。
  - 大きな音名・オクターブ表示、セント偏差、検出／目標周波数、ピークホールド付き 48 セグメント入力レベルバー。
  - **基準ピッチ変更**: A4 = 430〜450 Hz（デフォルト 440 Hz）を画面上部から 1 Hz 単位で変更可能。
  - **弦ロック機能**: 各弦カードをタップして特定の弦にロック（弦交換時や大幅なチューニング変更時に便利）。再タップまたは `UNLOCK` で自動判定に復帰。
  - **マイク感度（ノイズゲート）切替**: `SENS HI / MID / LO`（-56 / -50 / -42 dBFS）を環境に合わせて切替可能。
  - **画面 180° 回転**: USB-C ケーブルの向きや譜面台での設置に合わせてワンタップで上下反転。

### 対応ハードウェア

- **M5Stack Tab5**（ESP32-P4 / ES7210 デュアルマイク / 5インチ 1280×720 MIPI-DSI タッチディスプレイ）
  - 初期ハードウェア（`ILI9881C + GT911`）および後継リビジョン（`ST7123` / `ST7121`）の両方に対応できるよう、最新の `M5Unified` / `M5GFX` を使用しています。

### 開発環境・ビルド手順（PlatformIO）

#### 必要なツール

- [PlatformIO](https://platformio.org/)（VS Code 拡張機能または PlatformIO Core CLI）

#### ビルド＆書き込み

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
> ESP32-P4 向けに `pioarduino/platform-espressif32` の安定版リリース（`releases/download/stable/platform-espressif32.zip`）と `m5stack-tab5-p4` ボード定義を使用しています。

### ホスト上でのユニットテスト（DSP・音律ロジック）

ピッチ検出エンジン（`PitchDetector`）と音律・プリセット判定（`TunerMusic`）は標準 C++17 でハードウェア非依存に分離されており、PC 上で直接テストできます。

```bash
# clang++ / g++ で直接実行
clang++ -std=c++17 -O2 -Iinclude src/TunerMusic.cpp src/PitchDetector.cpp test/test_tuner_core.cpp -o test_tuner_core && ./test_tuner_core

# または PlatformIO native 環境で実行
pio test -e native
```

---

## License / ライセンス

MIT License — see [LICENSE](LICENSE) for details / 詳細は [LICENSE](LICENSE) を参照してください。
