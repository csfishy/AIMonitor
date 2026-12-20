#pragma once
// The parent keeps rendering the glass surface. Only the field being edited
// gets a native control, for selection, IME input and clipboard shortcuts.
namespace manager::submit {
enum Step { Edit, Review, Saved };
enum FileCommand { ShowFiles = 103000, PreviousFiles, NextFiles };
struct FileLine {
    W value;
    bool heading, continuation;
};
struct Draft {
    Files files;
    S sourceId, name, version, role;
    size_t actions = 0, sounds = 0;
    Sprite cover;
    S png;
    submission::Fields fields;
    optional<submission::Prepared> checked;
    Step step = Edit;
    bool rights = false, example = false;
    vector<FileLine> fileLines;
    int fileTop = 0, filePage = 1;
    W error;
    fs::path saved;
    W previousTitle;
    S &field(int code) {
        switch (code) {
        case Slug: return fields.slug;
        case Minimum: return fields.minimum;
        case Author: return fields.author;
        case License: return fields.license;
        case EnglishNote: return fields.en;
        default: return fields.zh;
        }
    }
};
unique_ptr<Draft> draft;
HWND editor{};
HFONT font{};
HBRUSH fill{};
int editing = 0;
bool active() { return bool(draft); }
void title() {
    if (window && active())
        SetWindowTextW(window, ((draft->fileLines.empty()
                                    ? tr(L"AI Monitor  ·  Submit a companion", L"AI Monitor  ·  精靈投稿")
                                    : tr(L"AI Monitor  ·  Public files", L"AI Monitor  ·  公開檔案")) + L" · " +
                                to_wstring(int(draft->step) + 1) + L"/3").c_str());
}
void endEdit() {
    if (!editor)
        return;
    auto child = exchange(editor, nullptr);
    editing = 0;
    DestroyWindow(child);
    if (font)
        DeleteObject(exchange(font, nullptr));
    if (fill)
        DeleteObject(exchange(fill, nullptr));
}
void resetInput() {
    endEdit();
    focus = hover = down = 0;
    buttons.clear();
    reading.move();
    if (window) {
        title();
        SetFocus(window);
        InvalidateRect(window, nullptr, FALSE);
    }
}
void leave(bool reopen = true) {
    if (!active())
        return;
    if (window)
        SetWindowTextW(window, draft->previousTitle.c_str());
    draft.reset();
    resetInput();
    if (window && reopen && current == Section::Create)
        creator::open(window);
}
struct Layout {
    float r, x, len, half, gap;
    Layout(float w, float h) {
        r = clamp(w * .34f, 309.f, 440.f);
        x = r + 26;
        len = w - x - 48;
        half = (len - 16) / 2;
        gap = clamp((h - 640) / 4, 0.f, 32.f);
    }
    BoxF field(int code) const {
        float edge = x + half + 16;
        switch (code) {
        case Slug: return box(x, 124, half, 38);
        case Minimum: return box(edge, 124, half, 38);
        case Author: return box(x, 199 + gap, half, 38);
        case License: return box(edge, 199 + gap, half, 38);
        case EnglishNote: return box(x, 274 + gap * 2, len, 38);
        default: return box(x, 349 + gap * 3, len, 38);
        }
    }
};
COLORREF rgb(Color c) { return RGB(c >> 16, (c >> 8) & 255, c & 255); }
void fit() {
    if (!editor)
        return;
    RECT a{};
    GetClientRect(window, &a);
    if (!a.right || !a.bottom)
        return;
    float z = centerZoom(a.right, a.bottom, GetDpiForWindow(window) / 96.f);
    auto b = Layout(a.right / z, a.bottom / z).field(editing);
    auto old = font;
    font = CreateFontW(-lround(15*z), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    SendMessageW(editor, WM_SETFONT, WPARAM(font), FALSE);
    if (old)
        DeleteObject(old);
    SetWindowPos(editor, HWND_TOP, lround((b.left + 10)*z), lround((b.top + 9)*z),
                 lround((b.right - b.left - 20)*z), lround(22*z), SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(editor, nullptr, TRUE);
}
LRESULT CALLBACK editProc(HWND w, UINT m, WPARAM a, LPARAM b, UINT_PTR, DWORD_PTR) {
    if (m == WM_KEYDOWN && (a == VK_ESCAPE || a == VK_RETURN || a == VK_TAB) && !GetPropW(w,L"Composing")) {
        int code = editing;
        // Finish the native message before changing focus or destroying its target.
        PostMessageW(GetParent(w), WM_APP + 81, a, code);
        return 0;
    }
    if (m == WM_CHAR && (a == VK_ESCAPE || a == VK_RETURN || a == VK_TAB))
        return 0;
    if (m == WM_IME_STARTCOMPOSITION)
        SetPropW(w, L"Composing", HANDLE(1));
    if (m == WM_IME_ENDCOMPOSITION || m == WM_NCDESTROY)
        RemovePropW(w, L"Composing");
    return DefSubclassProc(w, m, a, b);
}
void edit(int code) {
    if (!active() || draft->step != Edit || code < Slug || code > ChineseNote ||
        (code == Slug && draft->sourceId.starts_with("community.")) || !window)
        return;
    endEdit();
    editing = code;
    focus = code;
    editor = CreateWindowExW(WS_EX_LAYERED, L"EDIT", wide(draft->field(code)).c_str(),
                             WS_CHILD | ES_AUTOHSCROLL, 0,0,1,1,window, HMENU(750), inst, nullptr);
    require(editor != nullptr, "Cannot open editor");
    fill = CreateSolidBrush(rgb(ui::colors.field));
    SetLayeredWindowAttributes(editor, 0, 255, LWA_ALPHA);
    SetWindowSubclass(editor, editProc, 1, 0);
    SendMessageW(editor, EM_SETLIMITTEXT, code >= EnglishNote ? 1024 : 256, 0);
    fit();
    SetFocus(editor);
    SendMessageW(editor, EM_SETSEL, 0, -1);
    InvalidateRect(window, nullptr, FALSE);
}
void edited() {
    if (!draft || !editing || !editor || draft->step != Edit)
        return;
    wchar_t buf[1025]{};
    GetWindowTextW(editor, buf, 1025);
    draft->field(editing) = utf(buf);
    draft->error.clear();
    InvalidateRect(window,nullptr,FALSE);
}
void editorKey(int code, WPARAM key) {
    if (!active() || busy || processing || editing != code)
        return;
    endEdit();
    SetFocus(window);
    if (key == VK_TAB) {
        int next = code + (GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
        if (next < Slug || (next == Slug && draft->sourceId.starts_with("community.")))
            focus = SubmitBack;
        else if (next > ChineseNote)
            focus = VerifySubmission;
        else
            edit(next);
    }
    InvalidateRect(window,nullptr,FALSE);
}
void start(Files files, shared_ptr<Art> art, bool example = false) {
    auto next = make_unique<Draft>();
    next->example = example;
    next->fields = submission::defaults(files);
    if (example) {
        auto &sample = gallery::communityDemo::characters[0];
        next->fields.en = sample.en;
        next->fields.zh = sample.zh;
    }
    art->uploadPending();
    Surface tile;
    tile.begin(384,384);
    art->paint("idle", 0, 192, 370, 352, false, false);
    tile.finish();
    next->png = tile.png();
    next->cover.loadBytes({(BYTE*)next->png.data(), DWORD(next->png.size())});
    // Do not retain a second full set of decoded textures while validating.
    next->sourceId = art->id;
    next->name = art->name;
    next->version = art->ver;
    next->role = art->role;
    next->actions = art->actions.size();
    next->sounds = art->sounds.size();
    next->files = move(files);
    if (window) {
        wchar_t prior[256]{};
        GetWindowTextW(window, prior, 256);
        next->previousTitle = draft ? draft->previousTitle : W(prior);
    }
    gallery::trial::stop();
    if (creator::active())
        creator::suspend();
    draft = move(next);
    resetInput();
}
void example() {
    auto &sample = gallery::communityDemo::exhibits().front();
    auto data = collect({}, &sample.archive);
    auto art = decode(data, -1);
    start(move(data), move(art), true);
}

bool localSelection() {
    if (current != Section::Modules || gallery::browser.visible || !selected || !library.entries.contains(id))
        return false;
    auto &entry = library.entries.at(id);
    return !entry.builtin() && !entry.effective().failed && !gallery::tracked(id,entry.effective());
}
void choose(bool useSelected) {
    if (gallery::browser.reviewing || gallery::browser.download.active())
        return;
    if (useSelected && !localSelection())
        return;
    fs::path path;
    if (!useSelected) {
        wchar_t file[32768]{};
        OPENFILENAMEW o{sizeof(o)};
        o.hwndOwner = window;
        o.lpstrFile = file;
        o.nMaxFile = 32768;
        o.lpstrFilter = L"AIMonitor\0*.aimon-pet;manifest.json\0";
        W label = tr(L"Select your original companion", L"選取自己創作的精靈模組");
        o.lpstrTitle = label.c_str();
        o.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_EXPLORER | OFN_DONTADDTORECENT;
        if (!GetOpenFileNameW(&o))
            return;
        path = file;
    }
    auto loaded = background(tr(L"Checking source files…", L"正在檢查原始模組…"),
                             [path, catalog = library, key = id] {
        auto files = path.empty() ? catalog.files(catalog.entries.at(key).effective()) : collect(path);
        auto art = decode(files,-1);
        return pair{move(files),move(art)};
    });
    auto &a = loaded.second;
    // Do not let a file picker bypass the same restriction as the local library.
    if (a->id == "org.aimonitor.luna" ||
        (gallery::known.contains(a->id) && !gallery::known.at(a->id).community))
        throw runtime_error("Official companion");
    if (auto it = library.entries.find(a->id); it != library.entries.end()) {
        auto key = fingerprint(loaded.first);
        for (auto &e : it->second.versions)
            if (e.key == key && gallery::tracked(a->id,e))
                throw runtime_error("Gallery copy");
    }
    start(move(loaded.first), move(a));
}
fs::path privateFolder(W title=tr(L"Choose a local folder or a private reviewer inbox",L"選擇本機資料夾或審核者的私人收件匣"),
                       W ok=tr(L"Save pending ZIP here",L"在這裡儲存待審 ZIP")) {
    ComPtr<IFileOpenDialog> dialog;
    verify(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)));
    DWORD options = 0;
    verify(dialog->GetOptions(&options));
    verify(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST |
                               FOS_DONTADDTORECENT | FOS_NOCHANGEDIR));
    dialog->SetTitle(title.c_str());
    dialog->SetOkButtonLabel(ok.c_str());
    auto hr = dialog->Show(window);
    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED))
        return {};
    verify(hr);
    ComPtr<IShellItem> dest;
    verify(dialog->GetResult(&dest));
    PWSTR value{};
    verify(dest->GetDisplayName(SIGDN_FILESYSPATH, &value));
    fs::path dir(value);
    CoTaskMemFree(value);
    return dir;
}
void checkVersion(const gallery::Item &item) {
    if (auto it = gallery::known.find(item.id); it != gallery::known.end() &&
        (!it->second.community || version(item.version) <= version(it->second.version)))
        throw runtime_error("Existing submission version");
}
void validate() {
    auto &d = *draft;
    if (d.step != Edit)
        return;
    d.rights = false;
    d.error.clear();
    // The input editor has already been dismissed. The checked copy stays
    // immutable through review, regardless of edits to the original on disk.
    auto prepared = background(tr(L"Validating assets and metadata…", L"正在驗證素材和投稿資料…"), [&d] {
        return submission::prepare(d.files, d.fields, d.png);
    });
    if (!d.example)
        checkVersion(prepared.item);
    d.checked.emplace(move(prepared));
    d.step = Review;
    resetInput();
}
void save(const fs::path &directory) {
    auto &d = *draft;
    if (d.step != Review || !d.checked || !d.fileLines.empty() || !d.rights || (!d.example && directory.empty()))
        return;
    d.error.clear();
    if (!d.example)
        checkVersion(d.checked->item);
    d.saved = background(tr(L"Verifying the final ZIP…",L"正在複查待審 ZIP…"), [&d,directory] {
        auto bytes = submission::envelope(*d.checked,d.rights);
        if (d.example) {
            submission::inspect(bytes);
            return fs::path{};
        }
        return submission::deliver(directory,bytes);
    }, false);
    d.step = Saved;
    resetInput();
}
W reason(const S &key) {
    if (key == "Invalid LICENSE text")
        return tr(L"Save LICENSE as plain UTF-8 text. Remove any null bytes or hidden control characters.",
                  L"請將 LICENSE 另存為 UTF-8 純文字，並移除空字元及隱藏的控制字元。");
    if (key == submission::pack::badMetadata)
        return tr(L"Check the field types and array lengths in manifest.json. Keep personal notes in a separate file.",
                  L"請確認 manifest.json 的欄位型別與陣列長度，並將私人筆記另存於其他檔案。");
    if (key == "Invalid submission slug")
        return tr(L"Use a short ID starting with a–z or 0–9. Dashes and single dots are allowed.",
                  L"請用小寫英數字開頭的短代號，可用連字號或單一小數點。");
    if (key == "Invalid submission author")
        return tr(L"Enter a public creator name (up to 256 UTF-8 bytes).",L"請填寫公開署名，最多 256 個 UTF-8 位元組。");
    if (key == "Submission license conflict")
        return tr(L"The license differs from the pack with LICENSE. Update the source terms first.",
                  L"授權與附有 LICENSE 的原始模組不同，請先確認並修正原始授權。");
    if (key == "Invalid submission license")
        return tr(L"Specify your distribution license (up to 128 UTF-8 bytes).",L"請填寫允許散布作品的授權條款，最多 128 個 UTF-8 位元組。");
    if (key == "Invalid submission minimum")
        return tr(L"Use x.y.z between the pack's minimum and this app version.",L"請用 x.y.z 格式，介於模組原訂最低版本和目前程式版本之間。");
    if (key == "Invalid submission description")
        return tr(L"Write at least one description, up to 1,024 UTF-8 bytes each.",L"請至少填一種語言的簡介，每欄最多 1,024 個 UTF-8 位元組。");
    if (key == "Existing submission version")
        return tr(L"This ID is listed. Use a new ID or a newer version of your own work.", L"目錄已有此代號。請更換代號，或提高自己作品的版本。");
    if (key == "Gallery copy" || key == "Official companion")
        return tr(L"Choose your own original work. Gallery copies cannot be resubmitted.",L"請選擇自己的原創作品。從探索中心取得的模組無法直接轉投。");
    if (key == "Invalid submission PNG" || key == "PNG header")
        return tr(L"Check the PNG files. Re-export damaged artwork as a transparent PNG.",
                  L"PNG 圖檔異常，請確認圖檔完整，並重新匯出透明 PNG。");
    if (key == "Requires a newer AIMonitor")
        return tr(L"Update AIMonitor to meet this pack's minimum version.",L"模組需要較新的 AIMonitor，請先更新程式。");
    if (key == "Empty submission preview")
        return tr(L"The idle frame is transparent. Check the sprite and its crop.",L"待機預覽是全透明的，請檢查圖片與裁切範圍。");
    return tr(L"Check the pack or destination. ", L"請檢查模組或儲存位置。") + clean(wide(key)).substr(0,100);
}
// Read the exact sanitized manifest inventory and paths of the frozen review
// copy. Neither the source directory nor the proposed folder is enumerated.
void showFiles(Draft &d) {
    auto &prepared = d.checked.value();
    vector<FileLine> lines;
    auto heading = [&](W text) { lines.push_back({move(text),true,false}); };
    auto path = [&](const S &name) {
        // Published paths contain only ASCII. Split long components even on
        // the narrowest panel so a filename can never hide behind an ellipsis.
        for (size_t i = 0; i < name.size(); i += 36)
            lines.push_back({wide(name.substr(i,36)),false,i>0});
    };
    heading(tr(L"Listing and preview",L"刊登資料與預覽圖"));
    path("community/catalog-v1.json");
    path("community-owners-v1.json");
    path(prepared.item.preview);
    heading(tr(L"Download",L"下載檔案"));
    path(prepared.item.file);
    heading(tr(L"Inside the pack",L"模組內的檔案") + L"  ·  " + to_wstring(prepared.publicFiles.size()));
    for (auto &name : prepared.publicFiles)
        path(name);
    d.fileTop = 0;
    d.fileLines = move(lines);
    resetInput();
}
void wheel(int direction) {
    if (!draft || draft->fileLines.empty())
        return;
    auto &d = *draft;
    d.fileTop = clamp(d.fileTop + direction * 3, 0, max(0, int(d.fileLines.size()) - d.filePage));
}
void action(int command) {
    endEdit();
    if (window)
        SetFocus(window);
    try {
        if (command == SubmitFile || command == SubmitLocal || command == PickSource) {
            if (command == PickSource && (!active() || draft->example || draft->step != Edit))
                return;
            choose(command == SubmitLocal);
        } else if (active()) {
            auto &d = *draft;
            d.error.clear();
            if (!d.fileLines.empty()) {
                if (command == SubmitBack) {
                    d.fileLines.clear();
                    resetInput();
                } else if (command == PreviousFiles || command == NextFiles) {
                    d.fileTop = clamp(d.fileTop + (command == PreviousFiles ? -1 : 1) * d.filePage,
                                      0, max(0, int(d.fileLines.size()) - d.filePage));
                }
            } else if (command == SubmitBack) {
                if (d.step != Review)
                    leave();
                else {
                    d.step = Edit;
                    d.checked.reset();
                    d.rights = false;
                    resetInput();
                }
            } else if (command >= Slug && command <= ChineseNote)
                edit(command);
            else if (command == VerifySubmission)
                validate();
            else if (d.step == Review && command == ShowFiles)
                showFiles(d);
            else if (d.step == Review && command == Consent)
                d.rights = !d.rights;
            else if (d.step == Review && command == SaveSubmission && d.rights)
                save(d.example ? fs::path{} : privateFolder());
            else if (d.step == Saved && command == OpenFolder && !d.saved.empty()) {
                auto path = d.saved.parent_path();
                if (INT_PTR(ShellExecuteW(window, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
                    throw runtime_error("Cannot open folder");
            }
        }
    } catch (const Cancelled &) {
        if (draft)
            draft->error = tr(L"Validation cancelled.", L"已取消驗證。");
    } catch (const submission::Duplicate &) {
        draft->error = tr(L"This version already exists in that folder. No file was overwritten.",
                         L"該資料夾已有同版投稿，未覆寫檔案。");
    } catch (const exception &e) {
        auto message = reason(e.what());
        if (draft)
            draft->error = message;
        else if (window)
            MessageBoxW(window,message.c_str(), tr(L"Check your companion",L"請檢查投稿模組").c_str(), MB_ICONWARNING);
    }
    if (window)
        InvalidateRect(window,nullptr,FALSE);
}

void renderFiles(Draft &d, float x, float len, float h) {
    auto &p = ui::colors;
    const int count = int(d.fileLines.size());
    d.filePage = max(1, int((h - 296) / 23));
    d.fileTop = clamp(d.fileTop,0,max(0,count-d.filePage));
    int end = min(count,d.fileTop+d.filePage);
    label(tr(L"Public files",L"公開檔案"),x,87,len,35,p.accent,22,true);
    label(tr(L"Your ID, credit and version stay public after delisting. Check filenames, sprite sheets and license text for private information.",
             L"下架後仍會公開保留模組 ID、作者署名及版本。請確認檔名、完整精靈圖集和授權文字不含私人資訊。"),
          x,125,len,49,p.muted,14,false,0,true);
    glassui::well(x,180,len,h-284,12);
    for (int i=d.fileTop; i<end; ++i) {
        auto &row = d.fileLines[i];
        float y = 186 + 23.f*(i-d.fileTop);
        if (!row.heading && !row.continuation)
            dot(x+18,y+12,2.4f,p.muted);
        float indent = row.heading ? 12.f : row.continuation ? 42.f : 30.f;
        label(row.value,x+indent,y,len-indent-9,23,row.heading?p.accent:p.ink,13,row.heading);
    }
    button(SubmitBack,x,h-80,150,43,tr(L"Back to review",L"回到確認投稿"));
    label(format(L"{}–{} / {}",d.fileTop+1,end,count),x+157,h-80,len-367,43,p.muted,13,false,1);
    button(PreviousFiles,x+len-204,h-80,96,43,tr(L"Previous",L"上一頁"),false,d.fileTop>0);
    button(NextFiles,x+len-96,h-80,96,43,tr(L"Next",L"下一頁"),false,end<count);
}

void render(float w, float h) {
    auto &d = *draft;
    auto &p = ui::colors;
    Layout g(w,h);
    auto [r,x,len,half,gap] = g;
    const float mid = r / 2 + 4, bottom = h - 12;
    label(tr(L"Community submission",L"社群精靈投稿"),26,11,260,42,p.ink,20,true);
    float left = max(275.f, (w - 338) / 2);
    for (int i=0; i<3; ++i) {
        float a = left + 131*i;
        bool on = i <= int(d.step);
        if (i)
            line(a-31,32,a-10,32,p.edge,1);
        dot(a,32,11,on ? p.accent : p.edge);
        label(to_wstring(i+1),a-11,21,22,22,on ? p.field : p.ink,12,true,1);
        auto caption = i==0 ? tr(L"Details",L"作品資料") : i==1 ? tr(L"Review",L"確認投稿") : tr(L"Save",L"儲存待審");
        label(caption,a+17,15,77,34,on ? p.ink : p.muted,13,on);
    }
    button(CloseSettings,w-60,14,38,36,L"✕");
    reading.paint(22,65,r-36,bottom-65,18);
    reading.paint(r,65,w-r-22,bottom-65,18);
    auto badge = (d.example || portal::practicing()) ? tr(L"Practice · Nothing sent",L"示範模式 · 不送出") :
                d.step == Edit ? tr(L"Original pack",L"原始模組") : tr(L"Private · Pending review",L"私密 · 待審核");
    label(badge,30,82,r-52,28,p.accent,13,true,1);
    float stage = min(246.f,(h-397)*.75f), cy = 122 + (h-391)*.41f;
    dot(mid,cy,stage*.55f,p.accent,.04f);
    dot(mid,cy,stage*.44f,p.accent,.06f);
    d.cover.paint(box(mid-stage*.5f,cy-stage*.5f,stage,stage),box(0,0,384,384));
    label(clean(wide(d.name)),36,h-303,r-64,37,p.ink,23,true,1);
    W providers = d.role == "any" ? L"Codex  +  Claude" : d.role == "codex" ? L"Codex" : L"Claude";
    label(L"v"+wide(d.version)+L"    ·    "+providers,36,h-263,r-64,25,p.muted,13,false,1);
    line(45,h-216,r-37,h-216,p.edge);
    for (int i=0;i<2;i++) {
        float pos = mid + (i ? 1 : -1)*(r-55)*.24f;
        label(to_wstring(i ? d.sounds : d.actions),pos-55,h-198,110,32,p.ink,21,true,1);
        label(i?tr(L"Sounds",L"音效"):tr(L"Actions",L"動作"),pos-55,h-165,110,24,p.muted,13,false,1);
    }
    if (!d.example && d.step == Edit)
        button(PickSource,48,h-85,r-88,38,tr(L"Choose another pack",L"更換模組"));
    else
        label(d.example ? tr(L"In memory only",L"僅在記憶體中模擬") :
              tr(L"Verified pack  ·  ",L"已驗證模組  ·  ")+gallerySize(d.checked->item),
              32,h-82,r-56,32,p.accent,13,true,1);

    if (!d.fileLines.empty()) {
        renderFiles(d,x,len,h);
        return;
    }
    if (d.step == Edit) {
        auto input = [&](int code,W caption,W hint) {
            auto b = g.field(code);
            bool locked = code == Slug && d.sourceId.starts_with("community.");
            bool hot = !locked && (focus == code || hover == code || editing == code);
            label(caption,b.left,b.top-29,b.right-b.left,25,p.ink,13,true);
            rect(b.left,b.top,b.right-b.left,38,10,p.field,editing == code ? 1.f : .86f,
                 hot?p.accent:p.edge,hot?1.7f:1.f);
            if (!locked)
                buttons.push_back({code,b});
            auto &value = d.field(code);
            if (editing != code)
                label(value.empty()?hint:clean(wide(value)),b.left+11,b.top,b.right-b.left-22,38,
                      value.empty()||locked?p.muted:p.ink,14);
        };
        input(Slug,tr(L"Community ID  ·  community.",L"作品代號  ·  community."),L"my-pet");
        input(Minimum,tr(L"Minimum AIMonitor version",L"最低 AIMonitor 版本"),L"x.y.z");
        input(Author,tr(L"Creator name",L"作者署名"),tr(L"Public name or alias",L"公開名稱或筆名"));
        input(License,tr(L"Distribution license",L"散布授權"),tr(L"Your license, e.g. CC BY 4.0",L"例如 CC BY 4.0"));
        input(EnglishNote,tr(L"Description  ·  English",L"英文簡介"),L"What makes your companion special?");
        input(ChineseNote,tr(L"Description  ·  Traditional Chinese",L"繁體中文簡介"),
              tr(L"Optional if you wrote an English description",L"介紹一下這隻精靈的個性或特色"));
        label(tr(L"One language is enough. Blank descriptions use the other language.",
                 L"簡介至少填寫一種語言，留白的欄位會沿用另一種語言。"),
              x,393+gap*3,len,26,p.muted,13);
        if (d.error.empty() && !processing) {
            glassui::well(x,h-197,len,80,12);
            label(tr(L"Private review only",L"僅供私下送審"),x+16,h-192,len-32,26,p.accent,14,true);
            label(tr(L"We make a copy without source references or notes. Check the public file list before saving.",
                     L"驗證會建立副本，排除原始參考圖與創作筆記。儲存前可查看公開檔案清單。"),
                  x+16,h-166,len-32,41,p.muted,13,false,0,true);
        }
    } else if (d.step == Review) {
        auto &item = d.checked->item;
        label(tr(L"Validation passed",L"模組驗證通過"),x,87,len-168,35,p.accent,22,true);
        button(ShowFiles,x+len-154,86,154,35,tr(L"View public files",L"查看公開檔案"),false,!processing);
        label(wide(item.id)+L"    ·    "+wide(item.author)+L"    ·    "+wide(item.license),x,127,len,26,p.ink,14,true);
        label(wide(zh()?item.descriptionZh:item.descriptionEn),x,157,len,46,p.muted,14,false,0,true);
        line(x,217+gap,x+len,217+gap,p.edge);
        W rows[] = {
            tr(L"Actions, images, audio and compatibility",L"動作、圖像、音效及相容性"),
            tr(L"Creator credits, license and listing match the pack",L"署名、授權及刊登資料與模組一致"),
            tr(L"Preview, archive size and SHA-256 verified",L"預覽圖、檔案大小及 SHA-256 已核對")};
        for (int i=0;i<3;++i) {
            float y=240+gap+i*34;
            dot(x+11,y+12,10,p.accent,.16f);
            line(x+6,y+12,x+10,y+16,p.accent,1.8f);
            line(x+10,y+16,x+16,y+8,p.accent,1.8f);
            label(rows[i],x+33,y,len-33,24,p.ink,14,true);
        }
        auto contents = tr(L"ZIP contents",L"待審 ZIP 內容");
        if (d.files.contains("LICENSE"))
            contents += tr(L"  ·  Pack includes LICENSE", L"  ·  模組內含 LICENSE 授權檔");
        label(contents,x,348+gap,len,24,p.muted,13,true);
        label(L"companion.aimon-pet    ·    preview.png    ·    submission.json",x,374+gap,len,25,p.ink,13);
        if (d.error.empty() && !processing)
            label(d.example ? tr(L"Try the full workflow without writing or uploading a file.",L"這次只模擬投稿流程，不會寫入或上傳檔案。") :
                  tr(L"The ZIP is unencrypted. Save it locally or in a folder accessible only to you and the reviewer.",
                     L"待審 ZIP 未加密，請儲存在本機，或僅限你和審核者存取的資料夾。"),
                  x,h-234,len,55,p.muted,13,false,0,true);
        bool hot = hover == Consent || focus == Consent;
        buttons.push_back({Consent,box(x,h-168,len,65)});
        rect(x,h-168,len,65,12,p.accent,d.rights?.11f:.035f,hot||d.rights?p.accent:p.edge,1.2f);
        rect(x+15,h-146,21,21,6,d.rights?p.accent:p.field,1,p.accent,1.4f);
        if (d.rights) {
            line(x+20,h-136,x+24,h-132,p.field,2);
            line(x+24,h-132,x+31,h-140,p.field,2);
        }
        label(d.example ? tr(L"Simulate confirming distribution rights for the demo.",L"模擬確認示範作品的散布權。") :
              tr(L"I have permission to distribute the artwork and sounds under this license and agree to public listing after approval.",
                 L"我有權依所填授權條款散布本作品的圖像及音效，並同意審核通過後公開上架。"),
              x+51,h-163,len-66,55,p.ink,14,true,0,true);
    } else {
        auto &item = d.checked->item;
        label(d.example ? tr(L"Practice complete",L"投稿演練完成") : tr(L"Review ZIP saved",L"待審 ZIP 已儲存"),
              x,122,len,51,p.accent,25,true);
        label(d.example ? tr(L"No files were saved or sent.",L"沒有儲存或傳送任何檔案。") :
              tr(L"Share this ZIP privately with the reviewer. Saving does not publish the companion or confirm receipt.",
                 L"請將這份 ZIP 私下交給審核者。儲存檔案不代表對方已收件，作品也尚未公開。"),
              x,183,len,80,p.ink,15,false,0,true);
        glassui::well(x,296,len,143,14);
        label(wide(item.id+"-v"+item.version+".zip"),x+18,311,len-36,30,p.ink,15,true);
        label(d.example ? tr(L"Example only",L"示範檔名") : d.saved.parent_path().wstring(),
              x+18,345,len-36,74,p.muted,14,false,0,true);
    }
    if (!d.error.empty() || processing)
        label(processing?message:d.error,x,h-(d.step==Review?235:194),len,56,processing?p.accent:p.warn,14,true,0,true);
    line(x,h-95,x+len,h-95,p.edge);
    button(SubmitBack,x,h-80,150,43,d.step==Review ? tr(L"Back to edit",L"返回編輯") : tr(L"Back",L"返回"),false,!processing);
    if (d.step==Edit)
        button(VerifySubmission,x+len-204,h-80,204,43,tr(L"Validate pack",L"驗證模組"),false,!processing,true);
    else if (d.step==Review) {
        bool allowCloud=(!d.example && !demo && !viewerOnly) || portal::practicing();
        if (allowCloud) {
            float part=(len-174)/2;
            button(SaveSubmission,x+162,h-80,part,43,d.example ? tr(L"Simulate save",L"模擬儲存") : tr(L"Save ZIP…",L"儲存 ZIP…"),
                   false,!processing && d.rights);
            button(portal::Send,x+len-part,h-80,part,43,portal::practicing()?tr(L"Practice submission",L"演練雲端投稿"):tr(L"Submit online",L"雲端投稿"),false,!processing && d.rights,true);
        } else button(SaveSubmission,x+len-204,h-80,204,43,
               d.example ? tr(L"Simulate save",L"模擬儲存") : tr(L"Save review ZIP…",L"儲存待審 ZIP…"),false,!processing && d.rights,true);
    }
    else if (!d.saved.empty())
        button(OpenFolder,x+len-204,h-80,204,43,tr(L"Open folder",L"開啟資料夾"),false,true,true);
}
} // namespace manager::submit
