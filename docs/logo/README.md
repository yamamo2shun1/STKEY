# STKEY のロゴ

K の縦棒の 3 つの□がキー、右上の球がジョイスティック。STK と KEY が共有する K に、製品の 2 つの要素を入れている。

![STKEY](stkey-app-icon.svg)

## ファイル

SVG が元データ。同じ名前の PNG は SVG から書き出したもの（背景は透明。ロゴは幅 2000px、アイコンは幅 1024px）。

| ファイル | 使うところ |
|---|---|
| `stkey-logo-on-light` | 明るい地に置くロゴ |
| `stkey-logo-on-dark` | 暗い地に置くロゴ |
| `stkey-logo-black`、`stkey-logo-white` | 単色のロゴ（シルク、刻印、1 色の印刷） |
| `stkey-icon-*` | K だけのアイコン。種類はロゴと同じ |
| `stkey-app-icon` | 角丸の地が付いたアイコン |
| `stkey-favicon.svg` | `web/app/favicon.ico` の 32px と 48px の元 |
| `stkey-favicon-16.svg` | `web/app/favicon.ico` の 16px の元。□の隙間が潰れるので、縦棒を 1 本にしている |

`web/app/apple-icon.png`（180px）は、`stkey-app-icon.svg` の地の角丸をなくしたもの（角は iOS が丸める）。

## 色

| 色 | 値 |
|---|---|
| 球 | `#f5c42c` |
| 暗い地、明るい地の文字 | `#111214` |
| 暗い地の文字 | `#eef0f2` |

## 使い方の目安

- 高さ 20px より小さいところでは、ロゴではなく K のアイコンを使う（□の隙間が見えなくなるため）。
- 黄色の球は、黄色の地では使わず、単色のロゴにする。
