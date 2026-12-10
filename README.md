# wl_shimeji.swaysupport

Sway 向けの wl_shimeji プラグインです。フォーカスされている可視ウィンドウの矩形を wl_shimeji に渡し、対応するマスコットがウィンドウの上を歩いたり、側面を登ったりできるようにします。タイル配置・フローティング配置の Wayland および XWayland ウィンドウに対応します。

対象 ABI は **0.0.2**、プラグインのバージョンは **0.1.0** です。

## NixOS / Home Manager

既存の wl_shimeji を使い、`swaysupport` を単体パッケージとして追加します。Flake の入力に次を指定します。

```nix
inputs.shimeji-sway = {
  url = "path:/絶対パス/wl_shimeji.swaysupport";
  inputs.nixpkgs.follows = "nixpkgs";
  inputs.wl_shimeji.follows = "wl_shimeji";
};
```

`url` はローカルのチェックアウト先に合わせてください。公開リポジトリを使う場合は `github:<owner>/wl_shimeji.swaysupport` を指定できます。`wl_shimeji.follows` は、利用側の Flake にある同名の入力を使って、本体とプラグインの ABI を揃えます。

Home Manager の既存の `home.packages` に次のパッケージを追加します。

```nix
inputs.shimeji-sway.packages.${pkgs.stdenv.hostPlatform.system}.swaysupport
```

通常どおり Home Manager の構成を適用し、`~/.local/share/wl_shimeji/shimeji-overlayd.conf` にプラグインディレクトリを設定します。次は `home-manager.useUserPackages = true` でユーザー名が `alice` の例です。

```ini
plugins_location=/etc/profiles/per-user/alice/lib/wl_shimeji
ie_interactions=true
ie_throwing=false
```

設定するディレクトリは、Home Manager の `config.home.profileDirectory` に `/lib/wl_shimeji` を足したパスです。NixOS の `environment.systemPackages` に追加する場合は `/run/current-system/sw/lib/wl_shimeji` を使います。設定ファイルには絶対パスを記入してください。

次に Sway セッションで `shimeji-overlayd` が起動したとき、自動で読み込まれます。起動時に Sway セッションの `SWAYSOCK` が必要です。既存の起動設定に `-pl` がある場合は、その指定が優先されます。

プラグイン単体をビルドする場合は、リポジトリのルートで `nix build path:.#swaysupport` を実行します。共有ライブラリは `result/lib/wl_shimeji/libswaysupport.so` に置かれます。

## Makefile でビルド

GNU Make、GCC または Clang、pkg-config、json-c 0.17 以降の開発用ファイル、wl_shimeji ABI 0.0.2 のヘッダーと `libwayland-shimeji-plugins.so` が必要です。

```sh
make WL_SHIMEJI_PREFIX=/usr all check
make PREFIX="$HOME/.local" WL_SHIMEJI_PREFIX=/usr install
```

`WL_SHIMEJI_PREFIX` の既定値は `/usr/local` です。通常と異なる配置では `WL_SHIMEJI_CFLAGS` と `WL_SHIMEJI_LIBS` を指定できます。実行時にはビルド対象にした wl_shimeji の共有ライブラリを動的リンカーが見つけられる必要があります。

Nix 開発環境では `nix develop path:. --command make all check` を使えます。

## 動作と検証

- `SWAYSOCK` へ直接接続し、イベント購読と `GET_TREE` に個別の非ブロッキングソケットを使います。初回接続には有効な `SWAYSOCK` が必要です。
- ウィンドウ、ワークスペース、出力のイベントと 200 ms の定期取得で追従します。応答待ちの上限は 500 ms です。通信障害を検知すると対象を解除し、1 秒から最大 30 秒の間隔で再接続を試みます。Sway の再起動でソケットパスが変わった場合は、新しい `SWAYSOCK` を引き継いでデーモンを起動してください。
- 衝突判定にはグローバル論理座標を使用します。Sway が描くタイトルバーの高さを `deco_rect` から取得し、`rect` の上辺に加えます。異なるスケールでの出力間移動や Waybar がある場合の座標は、実機検証項目です。
- `make check` は IPC の部分読み込み・不正なフレーム、JSON とウィンドウ選択、通知順序、共有ライブラリのロード、模擬 IPC でのタイムアウト・再接続を検証します。
- 実機では、ウィンドウの開閉・リサイズ、フォーカスとワークスペースの変更に対して衝突対象が追従すること、タイルとフローティングの双方で歩行・登攀ができることを確認してください。

[wl_shimeji](https://github.com/CluelessCatBurger/wl_shimeji) · [Sway IPC](https://github.com/swaywm/sway/blob/master/sway/sway-ipc.7.scd)

## ライセンス

GPL-2.0-or-later。詳細は [LICENSE](LICENSE) を参照してください。
