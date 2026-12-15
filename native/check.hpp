int checkScan() {
    MSG msg;
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
    host = CreateWindowW(L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, inst, nullptr);
    logs::scan();
    while (scanning) {
        if (GetMessageW(&msg, nullptr, 0, 0) <= 0)
            return 1;
        if (msg.message == DISPATCH)
            dispatch();
    }
    ofstream info("scan.txt");
    for (int i = 0; i < 2; i++) {
        LL total = 0;
        int measured = 0;
        vector<S> stats;
        for (auto &t : rows[i]) {
            auto n = t.known ? t.used.total + t.child.total : -1;
            if (n >= 0) {
                measured++;
                total += n;
            }
            stats.push_back(to_string(t.end) + " " + to_string(n));
        }
        sort(stats.begin(), stats.end());
        ofstream values("scan" + to_string(i) + ".txt");
        for (auto &s : stats)
            values << s << "\n";
        info << rows[i].size() << " " << measured << " " << total << " " << unread[i] << "\n";
    }
    return 0;
}
