#pragma once
namespace creator {
fs::path choose(HWND w, bool save, W ext, W filename = L"") {
    wchar_t buf[32768]{};
    wcscpy_s(buf, filename.c_str());
    OPENFILENAMEW o{sizeof(o)};
    o.hwndOwner = w;
    o.lpstrFile = buf;
    o.nMaxFile = 32768;
    o.lpstrFilter = !save           ? L"Companion Pack\0manifest.json;*.aimon-pet\0"
                    : ext == L"zip" ? L"ZIP\0*.zip\0"
                    : ext == L"png" ? L"PNG\0*.png\0"
                                    : L"Companion Pack\0*.aimon-pet\0";
    o.lpstrDefExt = ext.c_str();
    o.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (!(save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o)))
        return {};
    if (save)
        require(lower(fs::path(buf).extension().wstring()) == L"." + ext, "Check filename extension.");
    return buf;
}
W prompt(W idea, int bits, bool chinese) {
    W result = chinese ? L"請依 AIMonitor Companion Pack v1 製作原創精靈，構想如下。\r\n"
                       : L"Create an original AIMonitor Companion Pack v1. Concept follows.\r\n";
    result += idea + (chinese ? L"\r\n指定動作與聲音  idle" : L"\r\nRequested poses and sounds  idle");
    int i = 0;
    for (W k : {L"work.desktop", L"work.write", L"work.machine", L"work.sweep", L"carried", L"blink", L"success",
                L"meeting.0", L"builtin audio cues"})
        if (bits & (1 << i++))
            result += L", " + k;
    result += chinese
                  ? L"\r\n先看工具包的 manifest-v1.schema.json 和 actions.json。保留角色參考圖與 "
                    L"character/identity.json，使用透明 "
                    L"PNG，統一腳底、眼睛、抓取點與配色，確認鏡射後文字和勾勾方向。更新時保留 id，遞增 "
                    L"version，只補缺少動作。用 AIMonitor-win-x64.exe 依序執行 "
                    L"--validate-pack、--missing-actions、--contact-sheet、--pack 資料夾 --output "
                    L"新檔.aimon-pet，交付模組、總覽圖及替代報告。請勿讀取對話或憑證、加入腳本、連網或上傳。"
                  : L"\r\nUse manifest-v1.schema.json and actions.json from the kit. Preserve "
                    L"character/reference.png and character/identity.json. Align transparent PNG frames at the "
                    L"feet, eyes and pickup point. Check mirrored marks. For updates keep the ID, increment the "
                    L"version and add missing poses. Run AIMonitor-win-x64.exe with --validate-pack, "
                    L"--missing-actions, --contact-sheet and --pack folder --output new.aimon-pet. Deliver the "
                    L"pack, sheet and report. Stay offline. No scripts, chat logs, credentials or uploads.";
    if (!(bits & 256))
        result += chinese ? L" 不新增音效。" : L" Do not add sounds.";
    return result;
}
INT_PTR CALLBACK dialog(HWND w, UINT m, WPARAM wp, LPARAM) {
    auto put = [&](int i, W s) { SetDlgItemTextW(w, i, s.c_str()); };
    try {
        if (m == WM_INITDIALOG) {
            SendDlgItemMessageW(w, 321, EM_SETLIMITTEXT, 131072, 0);
            SetWindowTextW(w, tr(L"Create & share", L"創作與分享").c_str());
            SendDlgItemMessageW(w, 320, EM_SETLIMITTEXT, 2047, 0);
            int i = 301;
            for (auto s : {tr(L"Character concept", L"角色構想"), tr(L"Computer", L"操作電腦"),
                           tr(L"Writing", L"寫作"), tr(L"Machine", L"操作機器"), tr(L"Sweeping", L"大掃除"),
                           tr(L"Lift", L"拎起"), tr(L"Blink", L"瞇眼"), tr(L"Success", L"完工"),
                           tr(L"Together", L"雙人互動"), tr(L"Sounds", L"音效"), tr(L"Copy prompt", L"複製提示詞"),
                           tr(L"Save creator kit", L"儲存創作工具包"), tr(L"Validate", L"驗證模組"),
                           tr(L"Preview", L"試演"), tr(L"Contact sheet", L"動作總覽圖"),
                           tr(L"Build pack", L"打包模組"), tr(L"Close", L"關閉")})
                put(i++, s);
            put(320, tr(L"Describe your original companion here.", L"一隻頭上有小星星的淡紫色雲朵精靈"));
            put(321, tr(L"Offline only. Choose manifest.json or a pack for each action. Nothing is sent to AI "
                        L"services.",
                        L"全程離線，不會傳送資料給 AI 服務。下方操作可選取 manifest.json 或模組檔。"));
            put(322, L"English");
            CheckDlgButton(w, 322, zh() ? BST_UNCHECKED : BST_CHECKED);
            for (int j : {302, 303, 306, 308, 310})
                CheckDlgButton(w, j, BST_CHECKED);
            return TRUE;
        }
        if (manager::processing && (m == WM_CLOSE || m == WM_COMMAND))
            return TRUE;
        if (m != WM_COMMAND)
            return FALSE;
        int id = LOWORD(wp);
        if (id == IDCANCEL || id == 317) {
            EndDialog(w, 0);
            return TRUE;
        }
        if (id == 311) {
            wchar_t idea[2048]{};
            GetDlgItemTextW(w, 320, idea, 2048);
            int mask = 0;
            for (int j = 0; j < 9; j++)
                if (IsDlgButtonChecked(w, 302 + j))
                    mask |= 1 << j;
            auto msg = prompt(idea, mask, !IsDlgButtonChecked(w, 322));
            put(321, msg);
            auto edit = GetDlgItem(w, 321);
            SendMessageW(edit, EM_SETSEL, 0, -1);
            SendMessageW(edit, WM_COPY, 0, 0);
            return TRUE;
        }
        if (id == 312) {
            auto file = choose(w, true, L"zip", L"AIMonitor-Creator-v1.zip");
            if (!file.empty()) {
                auto r = res(301);
                require(saveFile(file, S((char *)r.data, r.size)), "Cannot save kit");
                put(321, file.wstring());
            }
            return TRUE;
        }
        if (id < 313 || id > 316)
            return FALSE;
        auto file = choose(w, false, L"");
        if (file.empty())
            return TRUE;
        Project p;
        try {
            manager::background(
                tr(L"Checking pack…", L"正在驗證模組…"),
                [&] {
                    p.load(file);
                    return true;
                },
                false);
        } catch (const exception &) {
            put(321, wide(p.report["errors"].dump(2, 32, false, J::error_handler_t::replace)));
            return TRUE;
        }
        W summary = tr(L"Valid   ", L"驗證通過　") + wide(p.art->id) + L"   v" + wide(p.art->ver) +
                    tr(L"\r\nFallbacks   ", L"\r\n替代動作　") + to_wstring(p.report["missing"].size()) + L"\r\n";
        for (auto &[k, v] : p.report["fallback"].items())
            summary += wide(k) + L" → " + wide(v.get<S>()) + L"\r\n";
        for (auto &j : p.report["warnings"])
            if (!j.contains("resolved"))
                summary += wide(str(j, "file") + " " + str(j, "suggestion")) + L"\r\n";
        put(321, summary);
        if (id == 314) {
            W args = L"--preview-pack \"" + file.wstring() + L"\"";
            require(INT_PTR(ShellExecuteW(w, L"open", exe.c_str(), args.c_str(), nullptr, SW_SHOWNORMAL)) > 32,
                    "Cannot start preview");
        } else if (id >= 315) {
            bool sheet = id == 315;
            auto dest = choose(w, true, sheet ? L"png" : L"aimon-pet",
                               sheet ? L"contact-sheet.png" : wide(p.art->id + "-" + p.art->ver + ".aimon-pet"));
            if (dest.empty())
                return TRUE;
            if (lower(file.filename().wstring()) == L"manifest.json")
                require(!inside(file.parent_path(), dest), "Save outside the project.");
            require(!fs::exists(dest) || !fs::equivalent(file, dest), "Choose a different output.");
            if (sheet) {
                p.art->uploadPending();
                require(saveFile(dest, p.sheet(true)), "Cannot save sheet");
            } else
                manager::background(
                    tr(L"Packing…", L"正在封裝…"),
                    [&] {
                        require(saveFile(dest, packs::zip(p.data)), "Cannot save pack");
                        return true;
                    },
                    false);
            put(321, dest.wstring() + L"\r\n" + summary);
        }
        return TRUE;
    } catch (const exception &e) {
        put(321, wide(e.what()));
        return TRUE;
    }
}
void open(HWND w) {
    require(DialogBoxParamW(inst, MAKEINTRESOURCEW(300), w, dialog, 0) != -1, "Cannot open creator");
}
} // namespace creator
