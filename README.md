# Mio輸入法

通用型 Windows 系統輸入法，不內建字根表。匯入什麼字根表，它就是什麼輸入法。

開發目的：讓習慣嘸蝦米的人，有一支註冊進 Windows 系統、不搶鍵的輸入法。匯入你自己的嘸蝦米字根表（例如 `LiuCJK.txt`）即可使用，主表、日文表、簡體表以 `,,t`／`,,j`／`,,c` 切換。本程式不附字根表，字根表請自行準備；與嘸蝦米官方無關。

- 免安裝：整個資料夾放哪裡都可以，開 `MioImeSetup.exe` 按「註冊輸入法」後，語言列就會出現。
- 支援三張表並存：主表、日文表、簡體表，組字打 `,,t`／`,,j`／`,,c` 再按空白鍵切換。
- 沒組字時不搶鍵：空白鍵、冒號、數字、Enter 直接交給應用程式，例如 Photoshop 按住空白鍵拖圖不受影響。
- 螢幕左下角有標誌常駐，標誌字可在設定裡改；匯入 Liu 開頭的主字根表時自動填「嘸」。
- 支援 64 與 32 位元程式，並支援 Windows Store 程式；註冊時會給資料夾加沙箱唯讀權限，讓 Store 程式讀得到字根表，解除註冊時移除。語言列圖示是「M」一個字。程式未簽章，Windows 可能跳警告。

字根表請自行準備，本程式不附任何字根表。支援格式（UTF-8 與 UTF-16 皆可）：`字根碼 空白 候選1 候選2…`、`字根碼 TAB 字詞`、`字根碼,字詞`。

詳細註冊、更新與解除註冊方式見 [README.txt](README.txt)。

授權：[GPL-3.0](LICENSE)。打賞：https://ko-fi.com/shuhtaiwan

---

A generic Windows system IME with no built-in code table. Import a table, and it becomes that input method.

Why it exists: to give Boshiamy （嘸蝦米） users a proper system IME that registers with Windows and does not steal keys. Import your own Boshiamy table (e.g. `LiuCJK.txt`) and type; switch main / Japanese / Simplified tables with `,,t` / `,,j` / `,,c`. No table is bundled — bring your own. Not affiliated with the official Boshiamy.

- Portable: put the folder anywhere, open `MioImeSetup.exe` and click "Register IME", and it appears in the language bar.
- Three tables side by side (main / Japanese / Simplified), switched by typing `,,t` / `,,j` / `,,c` then Space while composing.
- It does not steal keys when not composing: Space, colon, digits and Enter go straight to the app, so holding Space to pan in Photoshop keeps working.
- A badge sits at the bottom-left of the screen; its character is configurable and auto-fills when a table whose filename starts with "Liu" is imported.
- Works in 64-bit and 32-bit programs and in Windows Store apps; registration grants the folder read-only sandbox access so Store apps can read the code table, and unregistering removes it. The language-bar icon is the letter "M". The binaries are unsigned, so Windows may show a warning.

Bring your own code table; none is bundled. Supported formats (UTF-8 or UTF-16): `code space cand1 cand2…`, `code TAB word`, `code,word`.

See [README.txt](README.txt) for registration, updating and unregistering.

License: [GPL-3.0](LICENSE). Tip jar: https://ko-fi.com/shuhtaiwan

---

字根表を内蔵しない汎用 Windows システム IME。字根表をインポートすれば、その入力方式になります。

開発目的：嘸蝦米（Boshiamy）に慣れた人が、Windows に登録できてキーを奪わない IME を使えるようにすること。自分の嘸蝦米字根表（例：`LiuCJK.txt`）をインポートすれば使えます。主表・日本語表・簡体字表は `,,t`／`,,j`／`,,c` で切り替え。字根表は付属しません。嘸蝦米公式とは関係ありません。

- インストール不要：フォルダをどこに置いても、`MioImeSetup.exe` で「登録する」を押せば言語バーに表示されます。
- 主表・日本語表・簡体字表の三表を併用でき、変換中に `,,t`／`,,j`／`,,c`＋スペースで切り替えます。
- 変換していないときはキーを奪いません。スペース、コロン、数字、Enter はそのままアプリへ渡るので、Photoshop でスペースを押しながらドラッグする操作も邪魔しません。
- 画面左下に表示文字が常駐し、設定で変更できます。ファイル名が「Liu」で始まる主表をインポートすると自動で入ります。
- 64 ビット／32 ビットプログラムと Windows Store アプリに対応。登録時にフォルダへサンドボックス向け読み取り専用権限を付け、Store アプリが字根表を読めるようにします（登録解除で削除）。言語バーのアイコンは「M」一文字です。未署名のため Windows の警告が出る場合があります。

字根表は各自でご用意ください。本プログラムには含まれていません。対応形式（UTF-8／UTF-16）：`コード 空白 候補1 候補2…`、`コード TAB 語`、`コード,語`。

登録・更新・登録解除の詳細は [README.txt](README.txt) を参照してください。

ライセンス：[GPL-3.0](LICENSE)。支援：https://ko-fi.com/shuhtaiwan
