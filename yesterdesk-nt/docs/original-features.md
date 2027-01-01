# オリジナル機能

yesterdesk-nt は XP の見た目と動きをそのまま再現するのが基本ですが、Windows には無い機能が 1 つあります。

## 「ファイル名を指定して実行」から Linux のコマンド

Win+R に `firefox` や `gedit ~/memo.txt` のように打つと、Linux のプログラムが起動します。設定は要らず、どのシェルでも使えます。

- **同じ名前なら Windows が先です。** Windows のプログラム、登録（App Paths）、ファイルのどれも無い名前だけを、Linux の `PATH` から探します。
  どちらにも無ければ、いつものエラーが出ます。`PATH` に無い Flatpak のアプリも、`.desktop` ファイルの名前の最後の部分
  （`org.example.App` なら `app`）で起動できます。
- **画面を出さないコマンドは端末で開きます。** `ls` や `top` などです。結果を読めるように、終わっても Enter を押すまで端末を閉じません
  （引数なしの `bash` などのシェルと、`htop` のように端末用のアプリとして登録されたものは、すぐに閉じます）。端末で開くかどうかは、`.desktop`
  ファイルの `Terminal`、無ければ使っているライブラリで決めます。分からないものは端末で開きます。
- 引数はそのままプログラムに渡し、`~/` だけをホーム フォルダーに置き換えます。`|`、`>`、`*`、`$HOME` などシェルの書き方は使えません。
  使うときは `sh -c "..."` と打ちます。

仕組み: `linuxrun.dll`（`xp-explorer/helpers/linuxrun.c`）が ShellExecute のフック（`IShellExecuteHook`）として、シェルのプロセスの中だけで
働きます。詳しくは [architecture.md](architecture.md) にあります。
