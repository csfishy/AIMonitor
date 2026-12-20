#pragma once
// Included inside manager::review. Progress belongs only to this decoded
// submission. A fresh selection, rescan or changed ZIP must start over.
struct MediaReview {
    struct Item {
        int kind;
        S key;
        size_t frame = 0;
        bool checked = false;
    };
    vector<Item> items;
    size_t cursor = 0;
    bool displayed = false, failed = false, actual = false;
    int tile=0, tileCount=1;

    void index(const Art &art, const vector<S> &poses) {
        items.push_back({Pictures,{}}); // Separate gallery cover.
        for (auto &[key,image] : art.textures)
            items.push_back({Pictures,key});
        for (auto &key : poses)
            for (size_t i=0; i<art.actions.at(key).frames.size(); ++i)
                items.push_back({Frames,key,i});
        for (auto &[key,wave] : art.waves)
            items.push_back({Sounds,key});
    }
    bool complete() const {
        return !items.empty() && all_of(items.begin(),items.end(),[](auto &i){return i.checked;});
    }
    W progress(int kind = 0) const {
        size_t done=0, total=0;
        for (auto &i : items)
            if (!kind || i.kind==kind) {
                ++total;
                if (i.checked) ++done;
            }
        return format(L"{} / {}",done,total);
    }
    void go(size_t n) {
        cursor=n;
        displayed=failed=actual=false;
        tile=0;
        tileCount=1;
    }
    void resume(int kind = 0) {
        size_t first=items.size();
        for (size_t n=0;n<items.size();++n)
            if (!kind || items[n].kind==kind) {
                if (first==items.size()) first=n;
                if (!items[n].checked) { go(n); return; }
            }
        if (first<items.size()) go(first);
    }
    void moveBy(int d) {
        if (d<0 && cursor) go(cursor-1);
        else if (d>0 && cursor+1<items.size()) go(cursor+1);
    }
    bool finish(bool success) {
        if (!displayed) return false;
        if (!success) {
            failed=true;
            return false;
        }
        items.at(cursor).checked=true;
        for (size_t offset=1;offset<items.size();++offset) {
            auto n=(cursor+offset)%items.size();
            if (!items[n].checked) { go(n); return false; }
        }
        return true;
    }
    bool handle(int code,const Art &art) {
        if (code>=Pictures && code<=Sounds) resume(code);
        if (code==PrevAsset || code==NextAsset) moveBy(code==PrevAsset?-1:1);
        auto &item=items.at(cursor);
        if (!displayed) return false;
        if (item.kind==Pictures && (code==ActualPixels || code==PrevTile || code==NextTile)) {
            if (code==ActualPixels) { actual=!actual; tile=0; }
            else tile=clamp(tile+(code==NextTile?1:-1),0,tileCount-1);
            displayed=false;
            return false;
        }
        if (item.kind!=Sounds) return code==Reviewed && finish(true);
        if (code!=ListenCue) return false;
        auto wave=art.waves.at(item.key);
        // Use the exact verified in-memory bytes. Block navigation while a
        // short cue plays, but keep the message pump and glass UI responsive.
        try {
            return finish(background(tr(L"Listening…",L"試聽中…")+L"   "+wide(item.key),
                          [wave]{return Audio::audition(*wave);},false));
        } catch (const exception &) {
            return finish(false);
        }
    }
    static BoxF fit(BoxF src,BoxF area) {
        float w=src.right-src.left, h=src.bottom-src.top;
        float k=min((area.right-area.left)/w,(area.bottom-area.top)/h);
        return box((area.left+area.right-w*k)/2,(area.top+area.bottom-h*k)/2,w*k,h*k);
    }
    // Large sheets can have pixels outside all declared frames. Review the
    // full sheet, or inspect it at native resolution without another decode.
    void picture(Sprite &image,float x,float y,float w,float h) {
        auto src=box(0,0,float(image.w),float(image.h));
        auto area=box(x+12,y+12,w-24,h-24);
        auto dst=fit(src,area);
        int dx=max(1,int((w-24)*zoom)), dy=max(1,int((h-24)*zoom));
        int columns=(image.w+dx-1)/dx, rows=(image.h+dy-1)/dy;
        tileCount=columns*rows;
        tile=min(tile,tileCount-1);
        W caption=format(L"{} × {} px",image.w,image.h);
        if (actual) {
            int l=tile%columns*dx, t=tile/columns*dy;
            int pw=min(dx,image.w-l), ph=min(dy,image.h-t);
            src=box(float(l),float(t),float(pw),float(ph));
            dst=box(roundf((x+w/2)*zoom-pw/2.f)/zoom,roundf((y+h/2)*zoom-ph/2.f)/zoom,pw/zoom,ph/zoom);
            caption+=format(L"  ·  {} / {}",tile+1,tileCount);
        }
        image.paint(dst,src);
        button(ActualPixels,x,y+h+10,98,36,actual?tr(L"Fit image",L"完整原圖"):tr(L"Actual size",L"原始大小"),actual);
        label(caption,x+103,y+h+10,w-206,36,ui::colors.muted,13,true,1);
        if (actual) {
            button(PrevTile,x+w-96,y+h+10,44,36,L"‹",false,tile>0);
            button(NextTile,x+w-44,y+h+10,44,36,L"›",false,tile+1<tileCount);
        }
    }
    static void framePair(const Art &art,const Item &item,float x,float y,float w,float h) {
        auto &p=ui::colors;
        auto &a=art.actions.at(item.key);
        auto &f=a.frames.at(item.frame);
        auto start=item.frame ? a.frames.at(item.frame-1).end : 0;
        line(x+w/2,y+12,x+w/2,y+h-12,p.edge);
        for (bool closed : {false,true}) {
            auto left=x+(closed?w/2:0);
            // Use the frame rectangle directly. A custom scale, offset,
            // anchor, blink timer or short frame cannot hide pixels here.
            auto &show=closed && art.blinkPose && !f.lids && !f.closedImage && art.actions.contains("blink")
                       ? art.resolve("blink").at(start) : f;
            auto dst=fit(show.src,box(left+14,y+16,w/2-28,h-64));
            auto *sheet=closed && show.closedImage ? show.closedImage : show.image;
            sheet->paint(dst,show.src);
            show.paintEyes(dst,closed);
            label(closed?tr(L"Eyes shut",L"閉眼圖層"):tr(L"Original frame",L"原始影格"),
                  left+4,y+h-42,w/2-8,32,closed?p.accent:p.muted,14,true,1);
        }
    }
    static void waveform(const S &wave,float x,float y,float w,float h) {
        // validateWave() already checked mono 24 kHz, 16-bit PCM and the
        // 5-second upper bound. Peak buckets show quiet tails as well.
        auto &p=ui::colors;
        size_t samples=(wave.size()-44)/2;
        constexpr int bars=84;
        float dx=(w-64)/bars;
        for (int i=0;i<bars;++i) {
            int peak=0;
            for (auto j=samples*i/bars;j<samples*(i+1)/bars;++j) {
                int value=int(u32(wave,44+j*2,2));
                peak=max(peak,abs(value>32767?value-65536:value));
            }
            float height=max(3.f,sqrtf(peak/32768.f)*(h-112));
            rect(x+32+dx*i,y+(h-height)/2-8,dx*.53f,height,dx*.26f,p.accent);
        }
        label(format(L"PCM   ·   24 kHz   ·   {:.2f} s",samples/24000.0),x+10,y+h-52,w-20,32,p.muted,14,true,1);
    }
    void render(Art &art,Sprite &thumb,float x,float w,float h) {
        auto &item=items.at(cursor);
        auto &p=ui::colors;
        label(tr(L"Media check",L"檢查素材")+L"    "+progress(),x,87,w-130,36,p.ink,19,true);
        button(Back,x+w-116,87,116,36,tr(L"Back",L"返回"));
        float col=(w-16)/3;
        for (int k=Pictures;k<=Sounds;++k) {
            auto type=k==Pictures?tr(L"Images",L"原圖"):k==Frames?tr(L"Frames",L"逐格"):tr(L"Audio",L"音效");
            button(k,x+(k-Pictures)*(col+8),139,col,37,type+L"  "+progress(k),item.kind==k,
                   k!=Sounds || !art.waves.empty());
        }
        bool sound=item.kind==Sounds;
        auto name=item.key.empty()?tr(L"Gallery cover",L"投稿縮圖"):clean(wide(item.key));
        auto title=item.checked?tr(L"Checked",L"已檢查"):tr(L"To check",L"待檢查");
        float top=230, height=h-top-169;
        label(name,x,184,w-128,40,p.ink,15,true);
        label(title,x+w-122,184,122,40,item.checked?p.accent:p.muted,13,true,2);
        glassui::well(x,top,w,height,14);
        W hint;
        if (sound) {
            waveform(*art.waves.at(item.key),x,top,w,height);
            hint=failed?tr(L"Playback failed. Check your audio output, then retry.",L"播放失敗。請檢查音訊輸出後重試。"):
                        tr(L"Listen to the whole clip to continue.",L"請完整試聽此音效，再繼續檢查。");
        } else if (item.kind==Frames) {
            framePair(art,item,x,top,w,height);
            auto &a=art.actions.at(item.key);
            auto start=item.frame?a.frames.at(item.frame-1).end:0;
            hint=tr(L"Frame",L"影格")+format(L"  {} / {}   ·   {} ms",item.frame+1,a.frames.size(),a.frames.at(item.frame).end-start);
        } else {
            auto &image=item.key.empty()?thumb:art.textures.at(item.key);
            picture(image,x,top,w,height);
        }
        if (!hint.empty()) label(hint,x,h-161,w,44,failed?p.warn:p.muted,14,false,1,true);
        button(PrevAsset,x,h-86,44,44,L"‹",false,cursor>0);
        button(NextAsset,x+54,h-86,44,44,L"›",false,cursor+1<items.size());
        label(format(L"{} / {}",cursor+1,items.size()),x+104,h-86,w/2-114,44,p.muted,13,false,1);
        auto action=sound?tr(L"Listen & continue",L"試聽後繼續"):
                    complete()?tr(L"Back to review",L"返回審核"):tr(L"Checked · Continue",L"已檢查，繼續");
        button(sound?ListenCue:Reviewed,x+w/2,h-86,w/2,44,action,false,true,true);
        displayed=true;
    }
};
