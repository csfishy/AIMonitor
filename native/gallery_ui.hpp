#pragma once
namespace manager {
void packTabs(float split) {
    float w = (split - 34) / 3;
    bool explore = gallery::browser.visible;
    button(All, 22, 148, w, 34, tr(L"My packs", L"我的精靈"), !explore && !favorites);
    button(Favorites, 28 + w, 148, w, 34, tr(L"Favorites", L"我的收藏"), !explore && favorites);
    W title = tr(L"✦ Explore", L"✦ 探索");
    int count = gallery::updateCount();
    if (count && !explore)
        title = tr(L"Updates ", L"有更新 ") + to_wstring(count);
    button(Explore, 34 + w * 2, 148, w, 34, title, explore, true, count && !explore);
}
W gallerySize(const gallery::Item &item) {
    return format(L"{:.1f} MiB", double(item.size) / MiB);
}
void portrait(const gallery::Item &item, float cx, float cy, float size) {
    if (item.builtin) {
        auto &art = defaults[item.mask == 1 ? 0 : 1];
        art->paint("idle", 0, cx, cy + size * .47f, size, false, false);
        return;
    }
    auto &b = gallery::browser;
    auto i = b.previews.find(item.previewSha256);
    if (i == b.previews.end()) {
        if (size > 100)
            label(b.failed.contains(item.previewSha256) ? tr(L"Preview unavailable", L"無法載入預覽")
                                                        : tr(L"Loading preview…", L"載入預覽中…"),
                  cx - 99, cy - 15, 198, 30, ui::colors.muted, 14, false, 1);
        else
            ::star(cx, cy, 10, ui::colors.accent);
        return;
    }
    auto &pic = i->second;
    float k = size / max(pic.w, pic.h);
    pic.paint(box(cx - k * pic.w / 2, cy - k * pic.h / 2, k * pic.w, k * pic.h),
              box(0, 0, float(pic.w), float(pic.h)));
}
// Only the artwork region is re-rendered on animation ticks.
W trialCaption() {
    if (gallery::trial::active())
        return tr(L"End trial", L"結束試用") + L"  ·  " + to_wstring(gallery::trial::remaining(ms())) + tr(L"s", L" 秒");
    return tr(L"Try on desktop  ·  60s", L"桌面試用  ·  60 秒");
}
W sceneTitle(const gallery::Showcase &player) {
    auto &key = player.scene().key;
    if (key.starts_with("work."))
        return jobTitle(*player.art(), key);
    if (key == "carried")
        return tr(L"Lift", L"被拎起來");
    if (key == "mini")
        return tr(L"Mini helper", L"迷你精靈");
    if (key == "guidance")
        return tr(L"Guidance", L"收到引導");
    if (key == "sleep")
        return tr(L"Nap time", L"睡覺");
    return tr(L"Task complete", L"工作完成");
}
void galleryCanvas(float w, float h, bool record) {
    auto &b = gallery::browser;
    auto &item = b.items.at(b.index);
    auto &player = b.player;
    float height = h - 337, cx = w * .255f, cy = 196 + (height - 48) / 2;
    float size = min({height - 80, w * .326f, 322.f});
    float time = player.elapsed * .001f;
    auto area = box(29, 199, w * .481f - 29, height - 58);
    if (record)
        animatedArea = area;
    reading.paint(22, 196, w - 44, height, 19, record);
    Color tint = item.mask == 1 ? 0x53dcbc : item.mask == 2 ? 0xffb371 : 0xac87f4;
    if (!ui::contrast) {
        auto g = tokenbar::gradient({22, cy}, {w * .65f, cy},
                                    {{0, ColorF(tint, .16f)}, {.43f, ColorF(tint, .23f)}, {1, ColorF(tint, 0.f)}});
        rt->FillRoundedRectangle(RoundedRect(box(22, 196, w - 44, height), 19, 19), g.Get());
    }
    Clip clip(area);
    if (!ui::contrast) {
        for (int r : {1, 2}) {
            float rx = size * (.45f + r * .08f);
            Transform turn(Mat::Rotation(-13.f, {cx, cy}));
            rt->DrawEllipse(Ellipse({cx, cy}, rx, .26f * rx), brush(pref.light ? 0x69588a : 0xffdfbb, .32f), 1.f);
        }
        for (int j = 0; j < 18; ++j) {
            float a = 2.f * float(pi) * j / 18;
            float glow = .5f + .5f * sinf(time * 2.1f + j * 1.7f);
            ::star(cx + cosf(a) * size * (.54f + .015f * (j % 3)),
                   cy + sinf(a) * size * .385f + 3.f * sinf(time * 1.4f + j),
                   (j % 3 ? 1.8f : 4.5f) * (.66f + .48f * glow), pref.light ? 0x987154 : 0xffdf9b, .42f + .56f * glow);
        }
        dot(cx, cy + .46f * size, .28f * size, 0x171336, .14f, .026f * size);
    }
    if (!player.actor) {
        portrait(item, cx, cy + 4 * sinf(time * 1.6f), size);
        return;
    }
    auto &key = player.scene().key;
    bool tall = key == "guidance" || key == "sleep" || key == "success" || key == "carried";
    float scale = tall ? .79f : .91f;
    player.draw(cx, cy + size * .435f, size * scale, !player.paused && hit(area, reading.point.x, reading.point.y));
    float len = min(w * .26f, 216.f), start = cx - len / 2;
    rect(start, area.bottom - 5, len, 2, 1, ui::colors.muted, .24f);
    rect(start, area.bottom - 5, max(2.f, len * player.elapsed / player.scene().duration), 2, 1, ui::colors.accent);
}
void mediaControls(float w, float h, bool enabled) {
    auto &b = gallery::browser;
    auto &player = b.player;
    float y = h - 191, cx = w * .255f;
    if (!player.actor) {
        if (enabled)
            button(GalleryPlay, cx - 103, y, 206, 36, tr(L"▶  Preview animation", L"▶  動態預覽"));
        return;
    }
    float len = min(400.f, w * .42f), x = cx - len / 2;
    button(GalleryBack, x, y, 35, 36, L"←", false, enabled);
    button(GalleryPlay, x + 41, y, 38, 36, L"", true, enabled);
    Color icon = enabled ? ui::colors.accent : ui::colors.muted;
    if (player.paused)
        poly({{x + 56, y + 11}, {x + 67, y + 18}, {x + 56, y + 25}}, icon, 1);
    else
        for (float dx : {55.f, 62.f})
            rect(x + dx, y + 11, 3, 14, 1, icon);
    label(sceneTitle(player), x + 85, y, len - 225, 36, ui::colors.ink, 13, true, 1);
    button(GalleryForward, x + len - 133, y, 35, 36, L"→", false, enabled);
    button(GalleryListen, x + len - 91, y, 91, 36, tr(L"♪  Listen", L"♪  試聽"), false, enabled);
}
void unlistedPanel(float w, float h) {
    auto &b = gallery::browser;
    auto &p = ui::colors;
    auto local = library.entries.find(b.wanted);
    bool installed = local != library.entries.end();
    auto name = installed ? clean(local->second.title) : wide(b.wanted);
    float cy = 196 + (h - 337) / 2, mid = w * .5f;
    animatedArea = {};
    reading.paint(22, 196, w - 44, h - 337, 19);
    rect(mid - 23, cy - 102, 46, 46, 23, p.accent, .12f, p.accent, 1.f);
    label(L"i", mid - 23, cy - 103, 46, 46, p.accent, 24, true, 1);
    label(name, 74, cy - 47, w - 148, 32, p.ink, 22, true, 1);
    auto state = b.catalog.active() ? tr(L"Checking the catalog…", L"正在查詢目錄…")
        : tr(L"This companion is missing from the current catalog.", L"目前的目錄中找不到這隻精靈。");
    label(state, 58, cy - 9, w - 116, 28, p.ink, 15, true, 1);
    label(installed ? tr(L"Your installed copy is unchanged.", L"已保留原本安裝的精靈。")
                    : tr(L"Choose another companion below or refresh the catalog.", L"請選擇下方其他精靈，或重新整理目錄。"),
          58, cy + 20, w - 116, 25, p.muted, 14, false, 1);
    if (installed)
        button(OpenUnlisted, mid - 105, cy + 62, 210, 38, tr(L"Open in My packs", L"前往我的精靈"), false, true, true);
}
void galleryDetail(float w, float h) {
    auto &b = gallery::browser;
    auto &p = ui::colors;
    bool getting = b.download.active();
    bool checking = processing;
    bool frozen = getting || checking;
    bool loading = b.catalog.active();
    auto &item = b.items[b.index];
    float cy = 196 + (h - 337) / 2;
    bool local = library.entries.contains(item.id);
    auto state = gallery::stateOf(item);
    bool newer = state == gallery::State::Update;
    bool waiting = b.demoUpdate && !local && gallery::demoKey.empty() && item.id == "org.aimonitor.luna";
    bool available = (local || item.compatible()) && !waiting;
    bool unrelated = item.community && (state == gallery::State::Local || state == gallery::State::Conflict);
    W versions = L"v" + wide(item.version);
    if (local && !item.builtin && (newer || state == gallery::State::NeedsApp || state == gallery::State::InUse))
        versions = L"v" + wide(library.entries.at(item.id).effective().ver) + L"  →  " + versions;
    galleryCanvas(w, h, true);
    mediaControls(w, h, !frozen && !loading && !b.reviewing && available && !unrelated);
    float x = w * .492f, len = w - x - 49, y = cy - 133;
    W tag = item.community
        ? (b.examples() ? tr(L"COMMUNITY DEMO", L"社群示範") : tr(L"COMMUNITY  ·  REVIEWED", L"社群創作 · 已審核"))
        : newer ? tr(L"UPDATE AVAILABLE", L"有新版本") : item.featured ? tr(L"FEATURED", L"本期精選") : tr(L"OFFICIAL", L"官方精靈");
    W providers = item.mask == 1 ? L"Codex" : item.mask == 2 ? L"Claude" : L"Codex  +  Claude";
    label(tag + L"     /     " + providers, x, y, len, 21, p.accent, 12, true);
    label(wide(item.name), x, y + 21, len, 48, p.ink, 34, true);
    auto credits = versions + L"    ·    " + wide(item.author);
    auto stats = to_wstring(item.actions) + tr(L" actions", L" 組動作") + L"     ·     " +
                 to_wstring(item.sounds) + (item.sounds == 1 ? tr(L" sound", L" 組音效") : tr(L" sounds", L" 組音效"));
    if (item.community)
        stats += tr(L"     ·     License   ", L"     ·     授權   ") + wide(item.license);
    if (item.community && b.reviewing) {
        label(credits, x, y + 68, len, 21, p.muted, 13);
        label(tr(L"License   ", L"授權　") + wide(item.license), x, y + 95, len, 55, p.ink, 14, true, 0, true);
        label(wide(item.id), x, y + 155, len, 22, p.muted, 13);
    } else {
        label(credits, x, y + 68, len, 20, p.muted, 13);
        label(wide(zh() ? item.descriptionZh : item.descriptionEn), x, y + 91, len, 60, p.ink, 15, false, 0, true);
        label(stats, x, y + 156, len, 22, p.muted, 13, true);
    }
    W caption = newer ? (b.hasSample() ? tr(L"Update", L"更新精靈")
                     : tr(L"Update", L"更新") + L"   ·   " + gallerySize(item))
        : local ? tr(L"Open in My packs", L"前往我的精靈")
        : !item.compatible() ? tr(L"Requires AI Monitor ", L"需要 AI Monitor ") + wide(item.minimum)
        : b.hasSample() ? tr(L"Install", L"安裝精靈")
        : tr(L"Install", L"安裝") + L"   ·   " + gallerySize(item);
    // A second click on Update must land on Cancel, at every DPI and window size.
    constexpr float gap = 10.f;
    const float halfWidth = (len - gap) / 2;
    bool equal = newer || item.community;
    const float leftWidth = equal ? halfWidth : min(185.f, len * .46f);
    if (b.reviewing && !frozen) {
        button(ConfirmUpdate, x, y + 190, halfWidth, 40,
               newer ? tr(L"Confirm update", L"確認更新") : tr(L"Confirm install", L"確認安裝"),
               false, b.matchesReview(), true);
        button(CancelUpdate, x + halfWidth + gap, y + 190, halfWidth, 40, tr(L"Cancel", L"取消"));
    } else if (frozen) {
        label(checking ? message : tr(L"Downloading  ", L"下載中  ") + to_wstring(b.percent) + L"%",
              x, y + 190, len - 120, 26, p.ink, 14, true);
        rect(x, y + 221, len - 130, 4, 2, p.muted, .23f);
        if (b.percent)
            rect(x, y + 221, (len - 130) * b.percent / 100.f, 4, 2, p.accent);
        if (!checking || canCancel)
            button(GalleryCancel, x + len - 110, y + 191, 110, 35, tr(L"Cancel", L"取消"));
    } else {
        button(DesktopTry, x, y + 190, leftWidth, 40, trialCaption(), gallery::trial::active(),
               !loading && available && !unrelated);
        button(GalleryGet, x + leftWidth + gap, y + 190, equal ? halfWidth : len - leftWidth - gap, 40, caption, false,
               !loading && available, true);
    }
    W note = b.notice;
    if (note.empty() && !frozen) {
        if (b.reviewing && !newer)
            note = b.examples() ? tr(L"Demo only. Closing this window discards your changes.", L"示範模式只會暫存精靈，關閉視窗後即清除。")
                               : tr(L"Check the creator and license before installing.", L"安裝前請先確認創作者與授權資訊。");
        else if (b.reviewing)
            note = tr(L"Replaces the installed version without a backup. Active companions keep their current look.",
                      L"更新後不保留舊版備份。正在工作的精靈會繼續使用原本的造型。");
        else if (waiting)
            note = tr(L"Preparing demo… Refresh if unavailable.", L"正在準備示範資料，無法載入時請重新整理。");
        else if (gallery::trial::active())
            note = tr(L"Drag your companion. Right-click or press Esc to end the trial.",
                      L"試著用滑鼠拎起精靈。按右鍵或 Esc 即可結束試用。");
        else if (newer)
            note = b.hasSample() ? tr(L"Previewing the update. Your installed version is unchanged.",
                                        L"目前正在預覽新版，本機精靈尚未變更。")
                                 : tr(L"Try the new version before updating. No backup is kept.",
                                      L"可以先試用新版。確認更新後不保留舊版備份。");
        else if (state == gallery::State::NeedsApp && local)
            note = tr(L"This update requires AI Monitor ", L"此更新需要 AI Monitor ") + wide(item.minimum);
        else if (state == gallery::State::InUse)
            note = tr(L"Update blocked. An assigned provider is no longer supported.",
                      L"新版不支援目前指定的工具，已保留本機版本。");
        else if (state == gallery::State::Conflict && item.community)
            note = tr(L"Creator or file mismatch. Your installed companion is protected.",
                      L"作者或檔案與安裝紀錄不符，已保留原本的精靈。");
        else if (unrelated)
            note = tr(L"A different local pack uses this ID. Your copy is protected.",
                      L"本機已有相同識別碼的其他模組，已保留本機版本。");
        else if (state == gallery::State::Conflict)
            note = tr(L"Different files share this version. Your local copy is protected.",
                      L"相同版本的檔案內容不同，已保留本機版本。");
        else if (state == gallery::State::Newer)
            note = tr(L"The installed version is newer. Preview uses your local copy.",
                      L"本機版本較新，預覽將使用本機模組。");
        else if (state == gallery::State::Current)
            note = tr(L"You have the latest version.", L"已安裝最新版本。");
        else if (local && !item.builtin)
            note = library.entries.at(item.id).broken()
                ? tr(L"Repair the local copy in My packs.", L"請到「我的精靈」修復本機模組。")
                : tr(L"Preview uses your local copy. Your settings stay the same.", L"預覽使用本機模組，不會更動目前設定。");
        else if (b.hasSample())
            note = tr(L"Preview only. Install to keep this companion.", L"目前僅供預覽。按「安裝精靈」才會加入我的精靈。");
        else if (b.examples() && !local)
            note = tr(L"Sample pack · Installations last until you close the demo.", L"示範作品 · 關閉示範視窗後不會保留安裝紀錄。");
        else if (available && !local)
            note = tr(L"Preview or trial loads ", L"預覽或試用會暫時載入 ") + gallerySize(item) +
                   tr(L" in memory without installing.", L"，不會安裝。");
        else if (local)
            note = tr(L"Try on your desktop without changing your settings.", L"可直接在桌面試用，不會更動目前設定。");
    }
    label(note, x, y + 234, len, 40, b.reviewing ? p.ink : p.muted, 12, b.reviewing, 0, true);
}
// A single glass track keeps the source separate from the library tabs.
void feedPicker(float x, float y, bool frozen) {
    auto &b = gallery::browser;
    auto &p = ui::colors;
    glassui::well(x, y, 222, 42, 18, false);
    for (int side = 0; side < 2; ++side) {
        int cmd = side ? CommunityFeed : OfficialFeed;
        float left = x + 4 + 107 * side;
        bool selectedFeed = b.community == bool(side);
        if (!frozen)
            buttons.push_back({cmd, box(left, y + 4, 107, 34)});
        if (selectedFeed)
            rect(left, y + 4, 107, 34, 14, p.accent, 1);
        else if (hover == cmd)
            rect(left, y + 4, 107, 34, 14, p.accent, .15f);
        if (focus == cmd)
            rect(left, y + 4, 107, 34, 14, 0, 0, p.ink, 1.5f);
        label(side ? tr(L"Community", L"社群") : tr(L"Official", L"官方"), left, y + 4, 107, 34,
              selectedFeed ? p.field : p.ink, 14, true, 1);
        if (!selectedFeed && gallery::updateCount(bool(side)))
            dot(left + 96, y + 12, 3, p.accent);
    }
}
void emptyGallery(float w, float h) {
    auto &b = gallery::browser;
    auto &p = ui::colors;
    float cy = (h + 175) / 2;
    bool loading = b.catalog.active(), filtered = b.community && b.provider && !b.latest.items.empty();
    bool missing = b.source == gallery::Source::Unavailable;
    bool demoLink = b.community && !loading && !filtered && !demo;
    animatedArea = {};
    reading.paint(22, 196, w - 44, h - 217, 18);
    if (demoLink) {
        cy += 36;
        gallery::communityDemo::invitation(w / 2, cy - 54);
    } else {
        ::star(w / 2 - 5, cy - 84, 17, p.accent, .92f);
        ::star(w / 2 + 16, cy - 96, 7, p.accent, .68f);
        ::star(w / 2 + 13, cy - 70, 5, p.accent, .56f);
    }
    auto heading = loading ? tr(L"Loading companions…", L"正在載入精靈…")
        : filtered ? tr(L"No companions match this filter", L"找不到符合條件的精靈")
        : missing ? tr(L"Catalog unavailable", L"暫時無法載入目錄")
        : tr(L"No community companions yet", L"社群精靈尚未上架");
    auto note = !b.notice.empty() ? b.notice
        : filtered ? tr(L"Select All to see every companion.", L"選擇「全部」即可查看所有社群精靈。")
        : missing ? tr(L"Try refreshing later. Your installed packs are still available.", L"請稍後再重新整理，已安裝的精靈仍可使用。")
        : tr(L"Community creations appear here after review.", L"社群作品通過審核後，就會在這裡公開。");
    label(heading, 50, cy - 47, w - 100, 40, p.ink, 21, true, 1);
    if (!loading)
        label(note, 54, cy - 3, w - 108, 32, p.muted, 14, false, 1);
    if (demoLink) {
        button(OpenCommunityDemo, w / 2 - 110, cy + 48, 220, 40,
               tr(L"Try three sample pets", L"體驗三隻示範精靈"), false, true, true);
        label(tr(L"Opens a temporary demo window.", L"將另開示範視窗，不會變更你的精靈。"),
              54, cy + 96, w - 108, 22, p.muted, 12, false, 1);
    }
}
void galleryPage(float w, float h, float split) {
    auto &b = gallery::browser;
    auto &p = ui::colors;
    bool frozen = b.download.active() || processing;
    bool loading = b.catalog.active();
    reading.paint(22, 65, w - 44, 67, 16);
    float picker = w * .46f - 111;
    label(tr(L"Companion Gallery", L"精靈探索中心"), 42, 71, picker - 52, 30, p.ink, 19, true);
    W subtitle = b.examples() ? tr(L"Offline demo · Temporary installs", L"離線示範 · 安裝僅在本次有效")
        : b.community ? tr(L"Reviewed community creations", L"通過審核的社群作品")
        : b.demoUpdate ? tr(L"Update demo · Simulated older copy", L"更新示範 · 使用模擬舊版")
        : library.transient() ? tr(L"Demo · Temporary installs", L"示範模式 · 安裝僅在本次有效")
        : tr(L"Official companions", L"官方精靈");
    label(subtitle, 42, 99, picker - 52, 23, p.muted, 13);
    feedPicker(picker, 78, frozen);
    W sourceLabel = b.examples() ? tr(L"Sample collection", L"示範作品") : loading ? tr(L"Refreshing…", L"更新目錄中…")
        : b.source == gallery::Source::Cached ? tr(L"Saved catalog", L"已載入快取")
        : b.source == gallery::Source::Older ? tr(L"Kept newer catalog", L"已保留較新的目錄")
        : b.source == gallery::Source::Offline ? tr(L"Offline · Saved catalog", L"離線 · 顯示上次的目錄")
        : b.source == gallery::Source::Unpublished ? tr(L"Not yet published", L"尚未發布")
        : b.source == gallery::Source::Unavailable ? tr(L"Gallery unavailable", L"無法載入目錄")
        : tr(L"Catalog refreshed", L"目錄已更新");
    label(sourceLabel, w - 378, 81, 206, 34, p.muted, 13, false, 2);
    button(RefreshGallery, w - 151, 81, 112, 34, tr(L"Refresh", L"重新整理"), false, !loading && !frozen);
    packTabs(split);
    if (b.community && b.latest.version && !b.latest.items.empty()) {
        const W labels[] = {tr(L"All", L"全部"), L"Codex", L"Claude"};
        for (int i = 0; i < 3; ++i) {
            float left = split + 17 + i * 71;
            button(ForAll + i, left, 149, 65, 32, labels[i], b.provider == i,
                   !frozen && !loading && !b.reviewing);
        }
    }
    if (b.items.empty()) {
        if (b.unlisted())
            unlistedPanel(w, h);
        else
            emptyGallery(w, h);
        return;
    }
    int count = int(b.items.size());
    int updates = gallery::updateCount(b.community);
    if (b.provider && updates)
        updates = int(count_if(b.items.begin(), b.items.end(), [](const auto &row) {
            return gallery::stateOf(row) == gallery::State::Update;
        }));
    if (updates)
        button(NextUpdate, w - 362, 148, 147, 34, tr(L"Updates", L"可更新") + L"  ·  " + to_wstring(updates),
               true, !frozen && !loading && !b.reviewing);
    label((b.unlisted() ? W(L"—") : to_wstring(b.index + 1)) + L"  /  " + to_wstring(count), w - 215, 148, 96, 34, p.muted, 13, false, 2);
    button(GalleryPrev, w - 104, 148, 36, 34, L"←", false, b.index > 0 && !frozen);
    button(GalleryNext, w - 58, 148, 36, 34, L"→", false, (b.unlisted() || b.index + 1 < count) && !frozen);
    if (b.unlisted())
        unlistedPanel(w, h);
    else
        galleryDetail(w, h);
    float width = (w - 68) / gallery::pageSize;
    for (int i = b.first(); i < min(count, b.first() + gallery::pageSize); ++i) {
        auto &entry = b.items[i];
        int cmd = GallerySlot + i - b.first();
        float l = 22 + (i - b.first()) * (width + 12), top = h - 125;
        if (!frozen)
            buttons.push_back({cmd, box(l, top, width, 106)});
        reading.paint(l, top, width, 106, 16);
        bool currentCard = !b.unlisted() && i == b.index;
        if (currentCard || hover == cmd || focus == cmd)
            rect(l, top, width, 106, 16, p.selected, .28f, p.accent, currentCard ? 2.f : 1.f);
        portrait(entry, l + 57, top + 55, hover == cmd ? 99.f : 91.f);
        label(wide(entry.name), l + 118, top + (entry.community ? 12 : 23), width - 128, 31, p.ink, 18, true);
        if (entry.community)
            label(wide(entry.author), l + 118, top + 42, width - 128, 20, p.muted, 12);
        bool update = gallery::stateOf(entry) == gallery::State::Update;
        auto kind = update ? tr(L"Update · v", L"可更新 · v") + wide(entry.version)
            : entry.builtin ? tr(L"Built-in", L"內建") : !library.entries.contains(entry.id)
            ? (entry.community ? (entry.mask == 1 ? W(L"Codex") : entry.mask == 2 ? W(L"Claude") : W(L"Codex + Claude"))
                               : gallerySize(entry)) : library.entries.at(entry.id).broken()
            ? tr(L"Needs repair", L"需要修復") : tr(L"Local copy", L"本機已有");
        label(kind, l + 118, top + (entry.community ? 65 : 54), width - 128, 25,
              update || entry.community ? p.accent : p.muted, 13, update || entry.community);
    }
}
} // namespace manager
