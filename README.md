# Mio輸入法

通用型 Windows 系統輸入法，不內建字根表。匯入什麼字根表，它就是什麼輸入法。

- 免安裝：整個資料夾放哪裡都可以，開 `MioImeSettings.exe` 按「註冊輸入法」後，語言列就會出現。
- 支援三張表並存：主表、日文表、簡體表，組字打 `,,t`／`,,j`／`,,c` 再按空白鍵切換。
- 沒組字時不搶鍵：空白鍵、冒號、數字、Enter 直接交給應用程式，例如 Photoshop 按住空白鍵拖圖不受影響。
- 螢幕左下角有標誌常駐，標誌字可在設定裡改；匯入 Liu 開頭的主字根表時自動填「嘸」。
- 只支援 64 位元程式；程式未簽章，Windows 可能跳警告。

字根表請自行準備，本程式不附任何字根表。支援格式（UTF-8 與 UTF-16 皆可）：`字根碼 空白 候選1 候選2…`、`字根碼 TAB 字詞`、`字根碼,字詞`。

詳細註冊、更新與解除註冊方式見 [README.txt](README.txt)。

授權：[GPL-3.0](LICENSE)。打賞：https://ko-fi.com/shuhtaiwan

---

A generic Windows system IME with no built-in code table. Import a table, and it becomes that input method.

- Portable: put the folder anywhere, open `MioImeSettings.exe` and click "Register IME", and it appears in the language bar.
- Three tables side by side (main / Japanese / Simplified), switched by typing `,,t` / `,,j` / `,,c` then Space while composing.
- It does not steal keys when not composing: Space, colon, digits and Enter go straight to the app, so holding Space to pan in Photoshop keeps working.
- A badge sits at the bottom-left of the screen; its character is configurable and auto-fills when a table whose filename starts with "Liu" is imported.
- 64-bit programs only; the binaries are unsigned, so Windows may show a warning.

Bring your own code table; none is bundled. Supported formats (UTF-8 or UTF-16): `code space cand1 cand2…`, `code TAB word`, `code,word`.

See [README.txt](README.txt) for registration, updating and unregistering.

License: [GPL-3.0](LICENSE). Tip jar: https://ko-fi.com/shuhtaiwan

---

字根表を内蔵しない汎用 Windows システム IME。字根表をインポートすれば、その入力方式になります。

- インストール不要：フォルダをどこに置いても、`MioImeSettings.exe` で「登録する」を押せば言語バーに表示されます。
- 主表・日本語表・簡体字表の三表を併用でき、変換中に `,,t`／`,,j`／`,,c`＋スペースで切り替えます。
- 変換していないときはキーを奪いません。スペース、コロン、数字、Enter はそのままアプリへ渡るので、Photoshop でスペースを押しながらドラッグする操作も邪魔しません。
- 画面左下に表示文字が常駐し、設定で変更できます。ファイル名が「Liu」で始まる主表をインポートすると自動で入ります。
- 64 ビットプログラムのみ対応。未署名のため Windows の警告が出る場合があります。

字根表は各自でご用意ください。本プログラムには含まれていません。対応形式（UTF-8／UTF-16）：`コード 空白 候補1 候補2…`、`コード TAB 語`、`コード,語`。

登録・更新・登録解除の詳細は [README.txt](README.txt) を参照してください。

ライセンス：[GPL-3.0](LICENSE)。支援：https://ko-fi.com/shuhtaiwan
