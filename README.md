# Goxvi — Vietnamese IME for Windows & macOS (Telex + VNI)

**Website: [goxvi.com](https://goxvi.com/)**

Bộ gõ tiếng Việt cho **Windows 10/11** (Text Services Framework — TSF) và **macOS 13+**
(InputMethodKit). Hai nền tảng dùng chung một engine C++20 (`goxvi-core`) nên gõ giống hệt nhau.
Hỗ trợ hai kiểu gõ, chọn trong settings app (default: Telex):
- **Simple Telex**: `aa ee oo dd aw ow uw uow` + dấu `s f r x j`, `z` xóa dấu — KHÔNG có
  `w` đứng một mình thành ư (gõ tiếng Anh không bị biến dạng).
- **VNI**: `a6/e6/o6` (â/ê/ô), `o7/u7` (+`uo7`→ươ), `a8` (ă), `d9` (đ), số `1-5` = dấu thanh.

`Esc` hủy gõ tiếng Việt
của từ đang gõ (khôi phục đúng phím thô, kiểu UniKey). Gõ sai → xóa lùi tự bật lại
tiếng Việt khi phần còn lại hợp lệ (`nhuwg`+⌫ → `như`). Phím điều hướng khi đang gõ
dở được chốt chữ trước rồi mới chuyển cho app (PageUp search history trên SSH đúng
prefix). **Gõ tắt** (macro kiểu UniKey): gõ trigger toàn chữ thường (vd `trc`), hết từ
tự thay bằng chuỗi mở rộng có dấu (vd `trước`); quản lý danh sách trong settings app,
bật/tắt riêng. Chi tiết kiến trúc: [docs/system-architecture.md](docs/system-architecture.md).
Composition ẩn (không gạch chân, UX như UniKey), engine thuần tách riêng để unit-test
không cần TSF/IMK, cấu hình qua JSON + settings app native mỗi nền tảng (Win32 / AppKit,
cùng link `goxvi-core`).

## Cài đặt (người dùng)

Tải ở trang [**Releases**](https://github.com/vivusk/goxvi/releases) (mỗi bản có cả hai file):

- **Windows** — `goxvi-setup-<version>.exe`: chạy (cần quyền admin — installer đăng ký bộ gõ
  machine-wide, cả x64 lẫn x86 cho app 32-bit như Zalo). Cài xong chuyển bàn phím sang
  **Goxvi** bằng `Win + Space`. Gỡ qua Settings → Apps như app thường.
- **macOS 13+** — `goxvi-<version>-macos.dmg` (universal Apple Silicon + Intel, ký Developer ID,
  đã notarize): mở DMG rồi mở `Goxvi.app` → app tự cài vào `~/Library/Input Methods/`. Lần đầu:
  Cài đặt → Bàn phím → Nguồn nhập → Sửa → **+** → Tiếng Việt → Goxvi (chưa thấy thì log out/in).
  Đảo Việt/Anh bằng **⌃⇧**. Chi tiết: [macOS](#macos).

Tự build installer từ source: Windows `.\scripts\build-installer.ps1` (cần Inno Setup 6) →
`dist\goxvi-setup-<version>.exe`; macOS `mac/scripts/release-dmg.sh` → `dist/goxvi-<version>-macos.dmg`.

## Phát hành (release)

Push tag `vX.Y.Z` → GitHub Actions ([.github/workflows/release.yml](.github/workflows/release.yml))
build + test cả hai nền tảng, ra `.exe` (Windows) và `.dmg` ký + notarize (macOS), rồi gắn vào
GitHub Release của tag. Chạy tay (Actions → release → Run workflow) chỉ build, tải ở mục
Artifacts. Job macOS cần 5 secrets (chứng chỉ Developer ID + Apple ID notarize) — liệt kê ở đầu
file workflow. Quy trình nhánh `dev` → snapshot `main` + tag: xem [CLAUDE.md](CLAUDE.md).

## Cấu trúc

| Thư mục | Nội dung |
|---|---|
| `core/` | `goxvi-core` — Telex state machine thuần C++20, không Windows API trong logic |
| `tsf/` | `goxvi-tsf.dll` — TSF text input processor (COM), thin shim over core |
| `tests/` | `goxvi-core-tests` — GoogleTest (FetchContent, pinned v1.14.0) |
| `settings/` | `goxvi-settings` → `Goxvi.exe` — Win32 native (~0.4 MB, /MT tĩnh, KHÔNG .NET), link `goxvi-core`, chỉnh `%APPDATA%\Goxvi\config.json` |
| `installer/` | `goxvi.iss` (Inno Setup 6) → `dist/goxvi-setup-<ver>.exe` |
| `docs/` | Kiến trúc, chuẩn code, changelog |
| `third_party/` | Vendored headers (nlohmann/json) |
| `scripts/` | build / register-tip / build-installer (PowerShell) |
| `.github/workflows/` | `release.yml` — CI build `.exe` + `.dmg` khi push tag `v*` |
| `mac/` | `Goxvi.app` — bản macOS (InputMethodKit, Objective-C++), dùng lại `goxvi-core`; xem [macOS](#macos) |

## Build Windows (C++)

Yêu cầu: VS 2022 (MSVC v143), CMake ≥ 3.26, Windows 11 SDK.

```powershell
.\scripts\build.ps1 -Config Debug -Test          # mặc định -Arch All: build CẢ x64 + x86
.\scripts\build.ps1 -Config Release -Arch x64    # chỉ 1 arch
# settings app (Goxvi.exe) build tự động cùng build.ps1 — không còn switch riêng
# hoặc thủ công (1 arch):
cmake --preset x64
cmake --build --preset x64-debug
ctest --preset x64-debug
```

`-Arch`: `x64` | `x86` | `All` (mặc định **All** — luôn build kèm bản 32-bit cho Win 10 x86).
Settings app (`Goxvi.exe`) build tự động theo từng arch cùng TIP. Test x86 chạy qua WoW64.

CRT link tĩnh (`/MT`) toàn cục — DLL load vào mọi process nên không phụ thuộc VCRuntime.

## Đăng ký TIP Windows (dev, 1 lần, cần admin)

```powershell
.\scripts\register-tip.ps1 -Config Debug   # regsvr32 goxvi-tsf.dll
.\scripts\unregister-tip.ps1 -Config Debug
```

Lưu ý: registry giữ **path tuyệt đối của 1 config** — đổi Debug↔Release phải chạy lại
script register với `-Config` tương ứng. Rebuild cùng config không cần đăng ký lại,
chỉ cần đóng app đang giữ DLL (Notepad...).

## Config

Windows `%APPDATA%\Goxvi\config.json`, macOS `~/Library/Application Support/Goxvi/config.json`
— cùng schema v1 (macOS thêm field `toggleHotkey`):

```json
{
  "version": 1,
  "toneStyle": "old",
  "inputMethod": "telex",
  "shortcutsEnabled": true,
  "autoCorrectEnabled": true,
  "shortcuts": [ { "trigger": "trc", "expansion": "trước" } ]
}
```

`autoCorrectEnabled` (mặc định bật): tự sửa 2 lỗi đảo phím khi gõ nhanh — dấu móc
`w` (ơ/ư/ă) ra trước nguyên âm (`twosi`/`twsoi` → `tới`), và coda cuối `ng`/`nh`/`ch`
gõ ngược thành `gn`/`hn`/`hc` (`cuxgn` → `cũng`, `nhahn` → `nhanh`, `sahcs` → `sách`). Chỉ sửa lúc chốt
từ và chỉ với từ không hợp lệ, không đụng gõ tay/tiếng Anh (có blocklist tiếng Anh).

`shortcuts`: mảng `{trigger, expansion}` (trigger toàn chữ thường a-z, expansion tự do
có dấu). `shortcutsEnabled` bật/tắt gõ tắt độc lập. Bật/tắt cả bộ gõ: Windows chuyển bàn
phím bằng `Win + Space`; macOS đảo Việt/Anh bằng ⌃⇧ (`toggleHotkey`).

Windows: DLL tự reload lazy theo mtime (throttle 2s, check lúc bắt đầu từ mới). File hỏng/thiếu →
dùng defaults. Settings app ghi atomic (temp + rename) và grant ACL đọc cho
`ALL APPLICATION PACKAGES` để TIP trong app UWP đọc được config.

## Settings app Windows

App thuần Win32 (`goxvi-settings` → `Goxvi.exe`), link `goxvi-core` để dùng lại
`parseConfigJson`/`serializeConfigJson` (schema JSON single-source, không khai lại DTO).
Build tự động cùng `.\scripts\build.ps1`; build lẻ:

```powershell
cmake --build --preset x64-release --target goxvi-settings
# ra: build\x64\settings\Release\Goxvi.exe
```

UI: form dọc/hẹp, tab control comctl32 (SysTabControl32) 3 thẻ Tổng quan / Bảng gõ tắt / Giới thiệu;
cửa sổ cố định (không maximize), single-instance, DPI PerMonitorV2. Không có .NET/WinUI/WASDK,
không cần resources.pri.

### Hỗ trợ Windows 10 32-bit (OS x86)

Windows 11 chỉ có bản 64-bit; hỗ trợ 32-bit **chỉ dành cho Windows 10 edition x86 thật**
(≥ 1809). Trên OS đó binary x86 chạy **native** (không WoW64), nên cần build cả TIP lẫn
Settings ra x86 — Win32 tĩnh `/MT` nên máy đích không cần cài .NET/runtime.

```powershell
# TIP + Settings x86 (Goxvi.exe build kèm theo preset)
cmake --preset x86; cmake --build --preset x86-release
# ra: build\x86\tsf\Release\goxvi-tsf.dll + build\x86\settings\Release\Goxvi.exe
```

`register-tip.ps1`/`unregister-tip.ps1` tự chọn arch theo bitness của OS chạy script
(`[Environment]::Is64BitOperatingSystem`): OS 32-bit → đăng ký DLL x86 (CLSID vào thẳng
`HKLM\...\CLSID`, không có Wow6432Node). Chú ý: **chưa test trên OS 32-bit thật** — mới xác
minh binary x86 chạy qua WoW64 trên máy 64-bit (cùng tập lệnh nên tương đương native x86).

## macOS

`Goxvi.app` cho macOS 13+ dựng trên InputMethodKit, dùng lại nguyên `goxvi-core` nên logic gõ
giống bản Windows (Telex/VNI, Esc, ⌫, gõ tắt, tự sửa). Quyết định thiết kế:
[mac/docs/project-overview-pdr.md](mac/docs/project-overview-pdr.md).

Phát hành từ 0.0.12 (cùng Release với bản Windows). **Cài cho người dùng**: tải
`goxvi-<ver>-macos.dmg` (universal, ký Developer ID, đã notarize), mở DMG rồi mở `Goxvi.app` → app tự chép vào `~/Library/Input Methods/`, đăng ký input source rồi
hướng dẫn bước cuối: Cài đặt → Bàn phím → Nguồn nhập → Sửa → **+** → Tiếng Việt → Goxvi
(macOS 26 chỉ ghi nhận bộ gõ bên thứ ba do người dùng tự thêm; bật bằng code là "bật ảo",
không chọn được trên thanh menu). Chưa thấy Goxvi trong danh sách thì log out/in.

**Đóng gói release** (PDR D10, cần chứng chỉ Developer ID + notarytool profile, xem đầu script):
`mac/scripts/release-dmg.sh` → `dist/goxvi-<ver>-macos.dmg` + `.sha256` local
(`SKIP_NOTARIZE=1` = chỉ ký). Bình thường CI tự chạy script này khi push tag (xem
[Phát hành](#phát-hành-release)); Release chỉ gắn `.dmg`.

Yêu cầu: Xcode (hoặc Command Line Tools, clang), CMake ≥ 3.26 (không cần ninja).

```bash
cmake --preset mac-debug && cmake --build --preset mac-debug && ctest --preset mac-debug
mac/scripts/install.sh release   # build mac-release, cài ~/Library/Input Methods/Goxvi.app, ký ad-hoc, đăng ký
mac/scripts/uninstall.sh         # tắt input source + xoá bundle
```

- `install.sh` in dòng `registered=N enabled=N`. Lần cài **đầu tiên** thường cần thêm "Goxvi"
  (Vietnamese) trong System Settings → Keyboard → Input Sources, hoặc **log out/in** một lần
  để macOS thấy input source; các lần cài sau không cần.
- Mỗi lần build lại phải `killall Goxvi` (script tự làm) rồi chọn lại Goxvi để macOS nạp binary mới.
- Đảo Việt/Anh: **⌃⇧** (nhấn rồi thả; đổi được trong Settings). Menu input trên thanh menu:
  Tiếng Việt / Telex / VNI / Settings….
- Config: `~/Library/Application Support/Goxvi/config.json` (cùng schema bản Win + field
  `toggleHotkey`). Settings/menu áp dụng ngay; sửa tay file thì `killall Goxvi`.

Chữ được chèn thẳng vào văn bản (composition ẩn, không gạch chân — như bản Win), Enter ngay sau
từ gửi ở lần bấm đầu (Telegram native macOS `ru.keepcoder.Telegram`, ô chat
Claude trong VSCode).

Hạn chế đã biết:
- iTerm2 (`com.googlecode.iterm2`) và Terminal.app (`com.apple.Terminal`) vẫn gõ bằng marked text
  (gạch chân) vì terminal bỏ qua lệnh thay chữ; danh sách hard-code ở `mac/src/insert-mode-policy.cpp`,
  không chỉnh qua config/Settings. Ô nhập không báo được vị trí con trỏ cũng dùng marked text.
- Gõ tắt / tự sửa rồi Enter ngay có thể phải bấm Enter 2 lần (chưa đo theo app).
- Click/chuyển app/đảo chế độ giữa từ: giữ đúng chữ đang hiện, không áp gõ tắt/tự sửa.
- ⌘Z hoàn tác theo từng lần chèn chữ, không theo cả từ.
- Trạng thái Việt/Anh không lưu qua lần khởi động (luôn bắt đầu ở tiếng Việt); icon menu tĩnh.
- Tương thích từng app chưa kiểm đủ (đã đo: Telegram, VSCode, Chrome, iTerm2; chưa kiểm tay: Safari,
  TextEdit, Notes, Messages, Claude.app, WebStorm, Terminal.app) — app ra chữ thừa: báo bundle ID để
  thêm vào danh sách marked. Chi tiết: mục "Tồn đọng tương thích" của PDR.

## Docs

Kiến trúc + các quyết định thiết kế: [docs/system-architecture.md](docs/system-architecture.md).
Toàn bộ tài liệu trong [docs/](docs/).

## Giấy phép

[MIT](LICENSE).
