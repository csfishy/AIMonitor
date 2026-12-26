#pragma once
// Included inside logs. Only offsets and digests survive a restart. Text lives
// on a shared row reference so the panel and the bar can reuse a single read.
namespace promptIO {
using Lines = map<uint64_t, W>;

W extract(const S &line, bool claude) {
    auto r = parse(line);
    if (claude) {
        auto &content = field(field(r, "message"), "content");
        if (str(r, "type") != "user" || flag(r, "isSidechain") || flag(r, "isMeta") ||
            flag(r, "isCompactSummary") || r.contains("toolUseResult") || has(content, "tool_result") ||
            str(r, "promptSource") == "system" || str(field(r, "origin"), "kind", "human") != "human")
            return {};
        auto text = commandPrompt(excerpt(content));
        return text.empty() && content.is_array() && !content.empty() ? L"Attachment" : text;
    }
    auto &p = field(r, "payload");
    auto &item = field(p, "item");
    auto kind = str(p, "type"), type = str(item, "type");
    if (str(r, "type") != "event_msg" ||
        !(kind == "user_message" ||
          (kind == "item_completed" && (type == "UserMessage" || type == "user_message"))))
        return {};
    auto text = excerpt(kind == "user_message" ? field(p, "message") : field(item, "content"));
    return text.empty() ? L"Attachment or other input" : text;
}

bool current(const PromptSource &src) {
    error_code ec;
    auto size = fs::file_size(src.path, ec);
    if (ec || size < src.size)
        return false;
    // An active plain log grows between the scan and hover. Existing
    // offsets stay bounded by src.size and each excerpt must still match
    // its original digest. A compressed stream must stay unchanged.
    if (size > src.size)
        return src.path.extension() == L".jsonl";
    return fs::last_write_time(src.path, ec) == src.modified && !ec;
}

// Offsets refer to uncompressed bytes. Plain transcripts seek directly to each
// requested line. Compressed transcripts stream once for the entire visible batch.
bool readLines(const PromptSource &src, Lines &lines) {
    if (lines.empty() || !current(src))
        return false;
    Handle file(CreateFileW(src.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    BY_HANDLE_FILE_INFORMATION info{};
    if (file.h == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file.h, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
        return false;
    auto next = lines.begin();
    uint64_t cursor = 0;
    S line;
    bool oversized = false;
    auto finish = [&] {
        if (!oversized)
            next->second = extract(line, src.claude);
        line.clear();
        oversized = false;
        ++next;
    };
    auto consume = [&](string_view block) {
        while (!block.empty() && next != lines.end()) {
            if (cursor < next->first) {
                size_t skip = size_t(min<uint64_t>(next->first - cursor, block.size()));
                block.remove_prefix(skip);
                cursor += skip;
                continue;
            }
            size_t n = min(block.size(), block.find('\n'));
            oversized |= line.size() + n > 32 * 1024 * 1024;
            if (!oversized)
                line.append(block.data(), n);
            cursor += n;
            if (n == block.size())
                break;
            finish();
            block.remove_prefix(n + 1);
            ++cursor;
        }
    };
    bool compressed = src.path.extension() == L".zst";
    unique_ptr<ZSTD_DStream, decltype(&ZSTD_freeDStream)> decoder(compressed ? ZSTD_createDStream() : nullptr,
                                                                  &ZSTD_freeDStream);
    if (compressed && (!decoder || ZSTD_isError(ZSTD_initDStream(decoder.get()))))
        return false;
    vector<char> in(compressed ? 131072 : 8192), out(compressed ? 131072 : 0);
    size_t remaining = 0;
    while (running && next != lines.end()) {
        if (!compressed && cursor < next->first) {
            LARGE_INTEGER at{};
            at.QuadPart = LL(next->first);
            if (next->first >= src.size || !SetFilePointerEx(file.h, at, nullptr, FILE_BEGIN))
                return false;
            cursor = next->first;
        }
        DWORD n = 0;
        if (!ReadFile(file.h, in.data(), DWORD(in.size()), &n, nullptr))
            return false;
        if (!n) {
            if (!remaining && !line.empty())
                finish();
            break;
        }
        if (!compressed) {
            consume({in.data(), n});
            continue;
        }
        ZSTD_inBuffer input{in.data(), n, 0};
        while (running && input.pos < input.size && next != lines.end()) {
            ZSTD_outBuffer output{out.data(), out.size(), 0};
            remaining = ZSTD_decompressStream(decoder.get(), &output, &input);
            if (ZSTD_isError(remaining))
                return false;
            consume({out.data(), output.pos});
        }
    }
    return running && current(src);
}

W verified(const PromptRef &ref, const Lines &lines) {
    const auto &text = lines.at(ref.offset);
    return !text.empty() && !ref.digest.empty() && updates::hash(utf(text)) == ref.digest ? text : W{};
}

// The UI owns the queue, requested flags and displayed text. One worker at a
// time receives a detached batch. Scrolling never blocks on disk I/O.
struct Request {
    shared_ptr<PromptRef> ref;
    W result;
};
using Batch = map<shared_ptr<const PromptSource>, vector<Request>>;
Batch pending;
bool busy = false;
void start();

void complete(const shared_ptr<Batch> &batch) {
    for (auto &[source, requests] : *batch)
        for (auto &job : requests)
            job.ref->text = job.result.empty() ? L"—" : move(job.result);
    if (panel && IsWindowVisible(panel))
        refreshPanel();
    tokenbar::refreshPrompt();
    busy = !pending.empty();
    if (busy)
        post(start);
}

void start() {
    auto batch = make_shared<Batch>();
    batch->swap(pending);
    try {
        thread([batch] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            for (auto &[source, requests] : *batch) {
                if (!running)
                    return;
                try {
                    Lines lines;
                    for (auto &job : requests)
                        lines.try_emplace(job.ref->offset);
                    if (readLines(*source, lines))
                        for (auto &job : requests)
                            job.result = verified(*job.ref, lines);
                } catch (...) {
                    // A missing or damaged transcript should not hide other tasks.
                }
            }
            post([batch] { complete(batch); });
        }).detach();
    } catch (...) {
        complete(batch);
    }
}
} // namespace promptIO

W readPrompt(const PromptRef &ref) {
    try {
        promptIO::Lines lines{{ref.offset, W{}}};
        if (ref.source && promptIO::readLines(*ref.source, lines))
            return promptIO::verified(ref, lines);
    } catch (...) {
    }
    return {};
}

W promptPreview(const shared_ptr<PromptRef> &ref) {
    if (!ref || !ref->source) return {};
    if (!ref->text.empty())
        return ref->text;
    if (!ref->requested && host && running) {
        promptIO::pending[ref->source].push_back({ref, {}});
        ref->requested = true;
        if (!promptIO::busy) {
            promptIO::busy = true;
            post(promptIO::start);
        }
    }
    return L"…";
}
W displayPrompt(const TaskRow &t) {
    return t.prompt.empty() ? promptPreview(t.deferred) : t.prompt;
}
