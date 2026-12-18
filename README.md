# Freque-AcidBass

ACID MACHINE（ブラウザ版）のベースシンセを、そのままDAWで鳴らせるようにしたプラグインです。
ACID MACHINE の「MIDI」ボタンで書き出したMIDIを、このプラグインのトラックで鳴らすと、**アクセントもスライドも、ACID MACHINE と同じように** 鳴ります。

- 音の作り方は ACID MACHINE と同じです（ノコギリ波/矩形波 → フィルター2段 → ディストーション → ディレイ）。
- つまみの名前と数字の範囲も、ACID MACHINE と同じです。ACID MACHINE で気に入った設定を、そのまま写せます。
- 鳴らせる音は1つずつ（モノ）。ベースが2台ほしいときは、プラグインを2つ立ち上げてください（ACID MACHINE の SYNTH 1 と SYNTH 2 に当たります）。
- Mac 用（VST3 と AU）。Studio One などで使えます。

## アクセントとスライドの伝え方（MIDIのCC）

ACID MACHINE が書き出すMIDIには、アクセントとスライドの印が入っています。

| 印 | 意味 |
|---|---|
| **CC16 が 64 以上** | その音は **アクセント**（大きく、フィルターが強く開いて、すぐ閉じる） |
| **CC65 が 64 以上** | その音は **スライド**（前の音から、なめらかにつながる） |
| ベロシティ 127 | アクセントと同じ扱い（鍵盤で弾くときに便利） |

- スライドは、**前の音がまだ鳴っているとき** だけ効きます（前の音が終わったあとの休符のあとでは、ふつうの音になります）。ACID MACHINE のMIDIは、スライドの前の音を少し長くして、次の音に重ねてあります。
- CCの値は、次に変えるまで続きます。ACID MACHINE のMIDIは、音ごとに、必要なときだけ送っています。
- DAWのピアノロールで、CC16・CC65のレーンを書き足せば、自分でアクセントやスライドを付けられます。
- 画面の右上の **ACC** と **SLIDE** のランプが、アクセント・スライドが効いたときに光ります。

## つまみ（ACID MACHINE と同じ）

- **TUNE**: 音の高さ。−12〜+12（半音）。ACID MACHINE の SYNTH 2 は、MIDIの音の高さを最初から1オクターブ上にして書き出します。
- **CUTOFF**: フィルターの開き具合。 **RESO**: 音のクセ。 **ENV MOD**: 音のはじめにフィルターが開く量。 **DECAY**: フィルターが閉じる速さ。
- **ACCENT**: アクセントのときの強さ。 **VOLUME**: 音量。
- **SAW / SQR**: 波形の切り替え。 **DIST**: ディストーション。 **DELAY**: ディレイ（長さは、DAWのテンポに合わせた付点8分）。
- 全部のつまみを大きくすると、とても大きな音になります。VOLUMEで調整してください。

## 注意

- ブラウザ版にあった、全体にかかるコンプレッサーは入っていません。
- 「音を離したら消える」長さは、ACID MACHINE と同じです。

## 作り方・入れ方

1. GitHub に、この中身を入れる（公開のリポジトリにすると、Actions が無料です）。名前は `freque-acidbass` がおすすめ。
   隠しフォルダ `.github` はドラッグで入りません。「Add file → Create new file」で `.github/workflows/build.yml` と名前を入れて、`build.yml` の中身を貼ってください。
2. 「Actions → build → Run workflow」を押して、Mac用に作る（10〜15分）。
3. できた zip の中の `Freque-AcidBass.vst3` を `~/Library/Audio/Plug-Ins/VST3/` に、`Freque-AcidBass.component` を `~/Library/Audio/Plug-Ins/Components/` に入れる。
4. ターミナルで、1回だけ： `xattr -cr ~/Library/Audio/Plug-Ins/VST3/Freque-AcidBass.vst3 ~/Library/Audio/Plug-Ins/Components/Freque-AcidBass.component`
5. Studio One を開き直す。

ライセンスは GPL-3.0 です（`NOTICE.md` を見てください）。
