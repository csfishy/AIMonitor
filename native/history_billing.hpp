#pragma once
#pragma comment(lib, "crypt32.lib")

// This file is included inside namespace logs. Only billing metadata crosses
// this boundary. Work directories and ownership IDs stay inside user DPAPI.
struct BillingBlob {
    DATA_BLOB data{};
    ~BillingBlob() {
        if (data.pbData) {
            SecureZeroMemory(data.pbData, data.cbData);
            LocalFree(reinterpret_cast<HLOCAL>(data.pbData));
        }
    }
};

J encodeBilling(const Billing &b) {
    try {
        J fields{{"schema", "aimonitor.billing.1"},
                 {"session", b.session},
                 {"source", b.source},
                 {"tool", b.tool},
                 {"agent", b.agent},
                 {"parent", b.parent},
                 {"first", b.first},
                 {"entry", b.origin.entry},
                 {"cwd", utf(b.origin.cwd)},
                 {"conflict", b.origin.conflict},
                 {"owners", b.owners},
                 {"messages", J::object()}};
        auto &messages = fields["messages"];
        for (const auto &[id, cost] : b.messages)
            messages[id] = J::array({cost.sequence, encodeTokens(cost)});
        auto plain = J::to_cbor(fields);
        if (plain.size() > MAXDWORD)
            return nullptr;
        DATA_BLOB src{DWORD(plain.size()), plain.data()};
        BillingBlob sealed;
        BOOL ok =
            CryptProtectData(&src, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &sealed.data);
        SecureZeroMemory(plain.data(), plain.size());
        if (!ok)
            return nullptr;
        auto &bytes = sealed.data;
        return J::binary(vector<BYTE>(bytes.pbData, bytes.pbData + bytes.cbData));
    } catch (...) {
        return nullptr;
    }
}

bool decodeBilling(const J &j, Billing &out) {
    try {
        if (!j.is_binary())
            return false;
        const auto &bytes = j.get_binary();
        if (bytes.empty() || bytes.size() > MAXDWORD)
            return false;
        DATA_BLOB src{DWORD(bytes.size()), const_cast<BYTE *>(bytes.data())};
        BillingBlob plain;
        if (!CryptUnprotectData(&src, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &plain.data))
            return false;
        const auto &p = plain.data;
        const auto fields = J::from_cbor(p.pbData, p.pbData + p.cbData, true, false);
        if (str(fields, "schema") != "aimonitor.billing.1" || !fields.at("first").is_number_unsigned() ||
            !fields.at("owners").is_object() || !fields.at("messages").is_object())
            return false;

        // Decode transactionally: a damaged record must not leak partial
        // ownership links into the fallback parse of the same transcript.
        Billing b;
        fields.at("session").get_to(b.session);
        fields.at("source").get_to(b.source);
        fields.at("tool").get_to(b.tool);
        fields.at("agent").get_to(b.agent);
        fields.at("parent").get_to(b.parent);
        fields.at("first").get_to(b.first);
        fields.at("entry").get_to(b.origin.entry);
        fields.at("conflict").get_to(b.origin.conflict);
        const auto &cwd = fields.at("cwd").get_ref<const S &>();
        if (b.first < 0 || b.origin.entry.size() > 64 || cwd.size() >= 8192 || cwd.find('\0') != S::npos)
            return false;
        b.origin.cwd = wide(cwd);
        if (utf(b.origin.cwd) != cwd)
            return false;
        fields.at("owners").get_to(b.owners);
        for (const auto &[id, row] : fields.at("messages").items()) {
            if (id.empty() || !row.is_array() || row.size() != 2 || !row[0].is_number_unsigned())
                return false;
            auto &cost = b.messages[id];
            row[0].get_to(cost.sequence);
            if (!decodeTokens(row[1], cost))
                return false;
        }
        out = move(b);
        return true;
    } catch (...) {
        return false;
    }
}

void testBillingCache() {
    Billing source, restored;
    source.origin = {"cli", L"C:\\Demo\\測試", true};
    source.session = "00000000-0000-0000-0000-000000000001";
    source.source = "assistant";
    source.tool = "tool";
    source.agent = "helper";
    source.parent = "parent";
    source.first = 1234;
    source.owners = {{"u:assistant", "turn"}, {"t:tool", "turn"}, {"a:helper", "turn"}};
    source.messages["main"] = {{32, 7, 9, 2, 41, 5}, 8};
    source.messages["child"] = {{4, 0, 2, 0, 6, 0}, 0};
    J blob = J::from_cbor(J::to_cbor(encodeBilling(source)));
    if (!decodeBilling(blob, restored) || restored.session != source.session || restored.source != source.source ||
        restored.tool != source.tool || restored.agent != source.agent || restored.parent != source.parent ||
        restored.first != source.first || restored.origin.entry != source.origin.entry ||
        restored.origin.cwd != source.origin.cwd || !restored.origin.conflict ||
        restored.owners != source.owners || restored.messages.size() != source.messages.size())
        throw runtime_error("Claude billing cache round trip");
    for (const auto &[id, expected] : source.messages) {
        const auto &got = restored.messages.at(id);
        if (got.sequence != expected.sequence || encodeTokens(got) != encodeTokens(expected))
            throw runtime_error("Claude cached message ownership and usage");
    }
    blob.get_binary().resize(8);
    if (decodeBilling(blob, restored) || decodeBilling(J::object(), restored) || restored.owners != source.owners)
        throw runtime_error("Corrupt Claude billing metadata must fall back to the source file");
}
