#pragma once
#include <future>
#include "gallery_transport.hpp"
#include "gallery_catalog.hpp"
#include "gallery_motion.hpp"
#include "gallery_trial.hpp"
#include "gallery_versions.hpp"
#include "community_demo.hpp"

namespace gallery {
constexpr wchar_t origin[] = L"https://raw.githubusercontent.com/csfishy/AIMonitor-Gallery/main/";
constexpr wchar_t releases[] = L"https://github.com/csfishy/AIMonitor-Gallery/releases/download/";
constexpr int pageSize = 3;

// A worker never owns a window, library, COM bitmap or settings state. Dropping
// the future discards late results without waiting for a stalled HTTP request.
struct Request {
    struct State {
        atomic_bool cancelled{false};
        atomic_size_t received{0};
    };
    shared_ptr<State> state;
    future<S> result;
    bool active() const { return result.valid(); }
    void provide(S value) {
        cancel();
        state = make_shared<State>();
        state->received = value.size();
        promise<S> response;
        result = response.get_future();
        response.set_value(move(value));
    }
    bool ready() const { return active() && result.wait_for(0ms) == future_status::ready; }
    void cancel() {
        if (state)
            state->cancelled = true;
        result = {};
        state.reset();
    }
    template<class F> void start(F fn) {
        cancel();
        auto next = make_shared<State>();
        packaged_task<S()> job([fn = move(fn), next] { return fn(*next); });
        auto response = job.get_future();
        thread(move(job)).detach();
        state = move(next);
        result = move(response);
    }
};

enum class Source { Loading, Fresh, Cached, Offline, Unavailable, Older, Unpublished };
struct Browser {
    vector<Item> items;
    // Each feed has its own revision history, even on a read-only disk.
    CatalogDocument latest, inactive;
    bool community = false, demoCommunity = false, pendingCommunity = false, lastCommunity = false;
    int provider = 0; // 0 = all, 1 = Codex, 2 = Claude
    bool examples() const { return community && demoCommunity && (demo || testing) && packs::library.transient(); }
    void selectFeed(const fs::path &root, bool communityFeed) {
        if (community != communityFeed)
            swap(latest, inactive);
        community = communityFeed;
        dir = root.empty() ? fs::path{} : root / (community ? L"CommunityGallery" : L"Gallery");
    }
    int index = 0, wheelRemainder = 0;
    int first() const { return index / pageSize * pageSize; }
    fs::path dir;
    Source source = Source::Loading;
    Request catalog, picture, download;
    S pendingPicture;
    map<S, Sprite> previews;
    set<S> failed;
    bool visible = false;
    int percent = 0;
    W notice;
    bool reviewing = false, demoUpdate = false;
    S wanted, replacing, expected;
    bool unlisted() const { return (latest.version || !items.empty()) && !wanted.empty(); }
    void dismissReview() {
        reviewing = false;
        replacing.clear();
        expected.clear();
    }
    bool matchesReview() const {
        if (items.empty() || unlisted() || expected.empty())
            return false;
        auto &item = items[index];
        if (community != item.community || expected != item.sha256)
            return false;
        if (replacing.empty())
            return community && stateOf(item) == State::Missing;
        return stateOf(item) == State::Update && packs::library.entries.at(item.id).versions.front().key == replacing;
    }
    void review() {
        auto &item = items.at(index);
        bool installing = community && item.community && stateOf(item) == State::Missing;
        packs::require(!unlisted() && (installing || stateOf(item) == State::Update) &&
                       !catalog.active() && !download.active(), "Pack unavailable");
        trial::stop();
        replacing = installing ? S{} : packs::library.entries.at(item.id).versions.front().key;
        expected = item.sha256;
        reviewing = true;
    }
    Purpose purpose = Purpose::Install;
    Showcase player;
    optional<Prepared> sample;
    S sampleDigest;

    bool hasSample() const {
        return sample && !items.empty() && !unlisted() && sample->art->id == items[index].id &&
               sampleDigest == items[index].sha256;
    }
    void selectPreview() {
        trial::stop();
        if (items.empty() || unlisted()) {
            player.load({});
            return;
        }
        auto &item = items.at(index);
        shared_ptr<packs::Art> art;
        if (item.builtin)
            art = packs::defaults[item.mask == 1 ? 0 : 1];
        else if (hasSample())
            art = sample->art;
        else if (auto local = packs::library.entries.find(item.id);
                 local != packs::library.entries.end() && stateOf(item) != State::Update &&
                 (!item.community || (stateOf(item) != State::Local && stateOf(item) != State::Conflict)))
            art = local->second.effective().texture.lock();
        player.load(art);
    }

    void leave() {
        dismissReview();
        wanted.clear();
        pendingCommunity = false;
        provider = 0;
        catalog.cancel();
        picture.cancel();
        download.cancel();
        trial::stop();
        player.load({});
        sample.reset();
        sampleDigest.clear();
        purpose = Purpose::Install;
        visible = false;
        previews.clear();
        failed.clear();
        items.clear();
        index = wheelRemainder = 0;
        notice.clear();
    }
    void choose(int i) {
        if (items.empty() || download.active())
            return;
        int previous = first();
        i = clamp(i, 0, int(items.size()) - 1);
        if (i == index && !unlisted())
            return;
        wanted.clear();
        dismissReview();
        index = i;
        selectPreview();
        notice.clear();
        if (first() != previous) {
            picture.cancel();
            previews.clear();
            failed.clear();
        }
    }
    void wheel(int delta) {
        if (items.empty() || download.active())
            return;
        wheelRemainder += delta;
        if (abs(wheelRemainder) >= WHEEL_DELTA) {
            choose(unlisted() ? 0 : index - wheelRemainder / WHEEL_DELTA);
            wheelRemainder %= WHEEL_DELTA;
        }
    }
    void assign(vector<Item> list, bool filtering = false) {
        dismissReview();
        S keep = !wanted.empty() ? wanted : items.empty() ? S() : items[index].id;
        remember(list, community);
        if (provider) {
            erase_if(list, [&](const Item &item) { return !(item.mask & provider); });
            // A filter change is not a withdrawal.
            if (filtering && none_of(list.begin(), list.end(), [&](const Item &item) { return item.id == keep; }))
                keep.clear();
        }
        items = move(list);
        stable_partition(items.begin(), items.end(), [](const Item &item) { return item.featured; });
        index = 0;
        for (int i = 0; i < int(items.size()); ++i)
            if (items[i].id == keep)
                index = i;
        // A refresh can revoke a pack or raise its minimum version.
        if (sample) {
            auto current = find_if(items.begin(), items.end(), [&](const Item &it) {
                return it.id == sample->art->id && it.sha256 == sampleDigest;
            });
            try {
                packs::require(current != items.end(), "Preview withdrawn");
                verifyPack(*current, *sample->art);
                packs::require(str(packs::manifest(sample->data.at("manifest.json")), "minAppVersion") ==
                                   current->minimum, "Preview requirements changed");
            } catch (...) {
                sample.reset();
                sampleDigest.clear();
            }
        }
        // Keep the previous selection as a missing target if a refresh
        // withdraws it. Index zero then anchors the first page only.
        wanted = !items.empty() && items.at(index).id == keep ? S{} : move(keep);
        notice = unlisted() ? tr(L"Not listed in this catalog.", L"這份目錄未收錄此精靈。") : W{};
        selectPreview();
        picture.cancel();
        previews.clear();
        failed.clear();
    }
    void filter(int mask) {
        if (!community || mask == provider || mask < 0 || mask > 2 || !latest.version ||
            catalog.active() || download.active() || reviewing)
            return;
        provider = mask;
        wheelRemainder = 0;
        assign(latest.items, true);
    }
    void refresh() {
        if (download.active() || catalog.active())
            return;
        dismissReview();
        if (!unlisted())
            notice.clear();
        failed.clear();
        if (examples())
            catalog.provide(communityDemo::catalog());
        else
            catalog.start([social = community](Request::State &task) {
                return fetch(W(origin) + (social ? L"community/catalog-v1.json" : L"catalog.json"),
                             packs::MiB, {}, task.cancelled);
            });
    }
    void showLatest() {
        if (visible)
            assign(latest.items);
        else
            remember(latest.items, community);
    }
    // Both the background update check and Explore use the same version
    // floor. A malformed or older cache cannot restore withdrawn listings.
    bool loadSaved() {
        bool current = false;
        if (!dir.empty()) {
            auto file = dir / L"catalog.json";
            try {
                auto doc = parseCatalogDocument(cached(file, packs::MiB), community);
                if (doc.version >= latest.version) {
                    latest = move(doc);
                    current = fresh(file);
                }
            } catch (...) {
                // A refresh can repair a missing or damaged cache.
            }
        }
        if (latest.version) {
            showLatest();
            source = Source::Cached;
        }
        return current;
    }
    // Only inspect the catalog on a visit to Companions. Never check it
    // during startup, scan task logs, or download pack files automatically.
    void checkInstalled() {
        if (visible || catalog.active() || testing || demo || packs::library.transient())
            return;
        bool installed[2]{};
        for (auto &[id, entry] : packs::library.entries)
            if (!entry.builtin() && tracked(id, entry.effective()))
                installed[entry.effective().community] = true;
        for (bool feed : {false, true}) {
            if (!installed[feed])
                continue;
            selectFeed(packs::library.root, feed);
            if (!loadSaved() && pref.autoCheck) {
                pendingCommunity = !feed && installed[1];
                refresh();
                return;
            }
        }
    }
    void enter(const fs::path &root, S target = {}, bool manual = false, bool communityFeed = false) {
        leave();
        visible = true;
        wanted = move(target);
        selectFeed(root, communityFeed);
        lastCommunity = communityFeed;
        source = Source::Loading;
        // Show the local copy immediately, but revalidate a community visit even within the six-hour TTL.
        if (!loadSaved() || manual || (community && !testing && !demo))
            refresh();
    }
    void acceptPublished(const fs::path &root,const S &raw) {
        auto doc=parseCatalogDocument(raw,true);
        auto &feed=community?latest:inactive;
        const auto file=root/L"CommunityGallery"/L"catalog.json";
        if(!root.empty()){
            try {
                auto saved=parseCatalogDocument(cached(file,packs::MiB),true);
                if(saved.version>feed.version) feed=move(saved);
            } catch (...) {} // Missing or corrupt cache is repaired from verified bytes.
        }
        if(community) catalog.cancel();
        pendingCommunity=false;
        if(doc.version>=feed.version){
            feed=move(doc);
            if(!root.empty())putCache(file,raw);
        }
        remember(feed.items,true);
        if(community && visible){

            showLatest();
            source=Source::Fresh;
        }
    }
    void loadPicture() {
        if (picture.active() || items.empty())
            return;
        for (int n = 0; n < pageSize; ++n) {
            int i = first() + (index + n) % pageSize;
            if (i >= int(items.size()))
                continue;
            auto &item = items[i];
            if (item.builtin || previews.contains(item.previewSha256) || failed.contains(item.previewSha256))
                continue;
            pendingPicture = item.previewSha256;
            if (examples()) {
                picture.provide(communityDemo::preview(item));
                break;
            }
            picture.start([item, root = dir](Request::State &task) {
                if (!root.empty()) {
                    auto file = root / L"thumbnails" / wide(item.previewSha256 + ".png");
                    auto png = cached(file, 2 * packs::MiB);
                    if (updates::hash(png) == "sha256:" + item.previewSha256)
                        return png;
                }
                return fetch(W(origin) + wide(item.preview), 2 * packs::MiB, {}, task.cancelled);
            });
            break;
        }
    }
    bool poll() {
        bool dirty = false;
        if (catalog.ready()) {
            try {
                auto raw = catalog.result.get();
                auto doc = parseCatalogDocument(raw, community);
                if (doc.version < latest.version) {
                    source = Source::Older;
                } else {
                    latest = move(doc);

                    showLatest();
                    source = Source::Fresh;
                    if (!dir.empty()) {
                        putCache(dir / L"catalog.json", raw);
                        trimCache(dir);
                    }
                }
            } catch (const NotPublished &) {
                // A missing endpoint is not an empty revision. Preserve any saved listing.
                source = latest.version ? Source::Offline : community ? Source::Unpublished : Source::Unavailable;
            } catch (...) {
                source = latest.version ? Source::Offline : Source::Unavailable;
            }
            if (!visible && pendingCommunity) {
                pendingCommunity = false;
                selectFeed(packs::library.root, true);
                if (!loadSaved() && pref.autoCheck)
                    refresh();
            }
            dirty = true;
        }
        if (picture.ready()) {
            try {
                auto png = picture.result.get();
                auto it = find_if(items.begin(), items.end(), [&](auto &v) { return v.previewSha256 == pendingPicture; });
                packs::require(it != items.end(), "Unknown thumbnail");
                verifyPreview(*it, png);
                if (demoUpdate && demoKey.empty() && it->id == "org.aimonitor.luna" &&
                    !packs::library.entries.contains(it->id) && !download.active()) {
                    seedExample(*it, png);
                    selectPreview();
                }
                Sprite pic;
                pic.loadBytes({(BYTE *)png.data(), DWORD(png.size())});
                vector<DWORD>().swap(pic.pixels);
                previews.emplace(pendingPicture, move(pic));
                if (!dir.empty()) {
                    auto path = dir / L"thumbnails" / wide(pendingPicture + ".png");
                    if (updates::hash(cached(path, 2 * packs::MiB)) != "sha256:" + pendingPicture) {
                        putCache(path, png);
                        trimCache(dir);
                    }
                }
            } catch (...) {
                failed.insert(pendingPicture);
            }
            dirty = true;
        }
        if (visible)
            loadPicture();
        if (download.active()) {
            int now = int(download.state->received.load() * 100 / items[index].size);
            dirty |= now != percent;
            percent = now;
        }
        return dirty;
    }
    void startDownload(Purpose request = Purpose::Install) {
        const auto &item = items.at(index);
        packs::require(!unlisted() && !item.builtin && item.compatible() && !catalog.active() && !download.active(),
                       "Unavailable pack");
        if (request == Purpose::Update || (community && request == Purpose::Install))
            packs::require(matchesReview(), "Selection is no longer current");
        notice.clear();
        percent = 0;
        purpose = request;
        if (examples()) {
            download.provide(communityDemo::archive(item));
            return;
        }
        download.start([item](Request::State &task) {
            return fetch(W(releases) + wide(item.release + "/" + item.file), item.size,
                         [&](size_t n) { task.received = n; }, task.cancelled);
        });
    }
};
Browser browser;
} // namespace gallery
