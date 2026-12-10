# ESP32-WROOM CAN ボタン送信機

ESP32-WROOM-32 系と TJA1441A を使い、標準 ID `0x505` の Classic CAN データフレームを 10 ms 周期（100 Hz）で送信します。起動時は OFF です。ボタンを押すたびに ON と OFF が切り替わり、ボタンを離してもその状態を保持します。LED は ON の間点灯します。ボタン入力は 20 ms のデバウンス付きです。起動時からボタンを押している場合は、一度離してから押すと切り替わります。

| 状態 | 40〜43 ビットの値 | 送信データ（8 バイト、16 進数） |
| --- | --- | --- |
| OFF（起動時） | `0x0` | `00 00 00 00 00 00 00 00` |
| ON | `0xF` | `00 00 00 00 00 0F 00 00` |

## 配線

ESP32 の 3.3 V GPIO に直結する構成では、VIO 端子を備えた **TJA1441A** を使用します。TJA1441B/D の I/O 電圧は VCC 基準のため、B/D を使う場合はレベル変換と品種に応じたモード端子の配線が必要です。 [NXP TJA1441 データシート](https://www.nxp.com/docs/en/data-sheet/TJA1441.pdf#page=13)

| 接続先 | ESP32 側・電源・バス側 |
| --- | --- |
| TJA1441A pin 1 `TXD` | GPIO21（ESP32 から出力） |
| TJA1441A pin 2 `GND` | ESP32・電源・CAN 相手機器の共通 GND |
| TJA1441A pin 3 `VCC` | 5 V |
| TJA1441A pin 4 `RXD` | GPIO22（ESP32 へ入力） |
| TJA1441A pin 5 `VIO` | ESP32 の 3.3 V |
| TJA1441A pin 6 `CANL` | バスの CANL |
| TJA1441A pin 7 `CANH` | バスの CANH |
| TJA1441A pin 8 `S` | GND（通常モード、LOW 固定） |
| ボタン | GPIO27 と GND の間。内部プルアップ使用 |
| 外付け LED | GPIO25 → 330 Ω → LED のアノード。カソードは GND |

TJA1441A を基板に直接載せる場合は、データシートの推奨回路に従って VCC と VIO をデカップリングしてください。CAN バスの物理的な両端には CANH–CANL 間に 120 Ω を各 1 本入れます。 [NXP TJA1441 データシート](https://www.nxp.com/docs/en/data-sheet/TJA1441.pdf)

## 変更する場所

- [`main/can_config.h`](main/can_config.h) で GPIO、標準 CAN ID、データ長、固定ペイロード、ボタンで切り替えるフィールドを設定します。
- `CAN_BUTTON_START_BIT` はビットの開始位置、`CAN_BUTTON_WIDTH` はビット幅です。先頭バイトの LSB がビット 0 なので、ビット 40〜43 は 6 バイト目の下位 4 ビットです。固定ペイロードの他のビットは保持されます。
- `CAN_BUTTON_OFF_VALUE` と `CAN_BUTTON_ON_VALUE` は各状態のフィールド値です。初期設定の ON 値 `UINT64_C(0xF)` で、4 ビットすべてが 1 になります。
- 通信速度は `idf.py menuconfig` の **CAN button transmitter → CAN bitrate** で選びます。初期値は 500 kbit/s で、125・250・500・800 kbit/s と 1 Mbit/s に対応します。変更後は再ビルドして書き込みます。

## ビルドと動作確認

ESP-IDF 5.5 のターミナルで、このディレクトリを開いて実行します。`COMx` は接続した ESP32 のポートに置き換えてください。

```powershell
idf.py set-target esp32
idf.py menuconfig
idf.py build
idf.py -p COMx flash monitor
```

ベンチ上で、同じ通信速度に設定した CAN インターフェースを通常モード（ACK を返す設定）で接続します。`0x505` が約 10 ms 間隔で受信でき、押すたびに 6 バイト目と LED が切り替わり、離しても状態が保持されることを確認します。LED はボタン値に連動し、CAN の送信結果は示しません。 [ESP-IDF TWAI ドキュメント](https://docs.espressif.com/projects/esp-idf/en/v5.5-beta1/esp32/api-reference/peripherals/twai.html)
