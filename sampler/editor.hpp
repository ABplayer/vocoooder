// SPDX-License-Identifier: GPL-2.0-only
// The draft is independent of the bank used in the audio callback.
#pragma once
namespace editor {
using slices::Cut;
using slices::Project;
using slices::Error;
Project doc;
wstring title,info=L"拖入 WAV 自动分字。也可以直接打开之前保存的 VCS 工程。";
int selected=0,cursor=-1,gap=70,drag=0,lo=0,hi=0,anchor=0,downX=0;
int start=-1,finish=-1;
bool visible=false,resume=false;
struct State {vector<Cut> cuts;int index,cursor,start,finish,lo,hi;};
vector<State> undo,redo;
future<slices::Bank> job;
atomic<int> progress{0};
bool busy(){return job.valid();}
bool loaded(){return !doc.audio.empty();}
int count(){return int(doc.cuts.size());}
int length(){return int(doc.audio.size());}
bool range(){return start>=0 && finish>start;}
Cut& current(){return doc.cuts.at(selected);}
wstring ms(int frames){return fmt(frames/48.,0)+L" ms";}
wstring seconds(int f){return fmt(f/double(SR),3)+L" s";}
wstring number(int i){return (i<9?L"0":L"")+to_wstring(i+1);}
void refresh(){InvalidateRect(win,nullptr,FALSE);}
void clearRange(){start=finish=-1;}
State state(){return {doc.cuts,selected,cursor,start,finish,lo,hi};}
void remember(){
    if(undo.size()>=48) undo.erase(undo.begin());
    undo.push_back(state());redo.clear();
}
void restore(vector<State>& from,vector<State>& to){
    if(from.empty())return;
    to.push_back(state());auto& s=from.back();
    doc.cuts=move(s.cuts);selected=s.index;cursor=s.cursor;
    start=s.start;finish=s.finish;lo=s.lo;hi=s.hi;
    from.pop_back();
}
void fit(){lo=0;hi=length();}
void viewport(int center,int span){
    span=clamp(span,min(length(),4800),length());
    lo=clamp(center-span/2,0,length()-span);hi=lo+span;
}
void focus(int i){
    clearRange();
    if(!count()){selected=0;cursor=0;return;}
    selected=clamp(i,0,count()-1);
    auto& c=current();
    cursor=(c.begin+c.end)/2;
    if(c.begin<lo || c.end>hi)viewport(cursor,max(hi-lo,(c.end-c.begin)*3/2));
}
bool valid(const Cut& c){
    auto root=c.root*exp2(c.octave);
    return c.usable() && root>=75 && root<=950;
}

// Range audition never changes the cuts, including during a loop.
ma_device monitor{};
slices::Audio sound;
atomic<size_t> playbackPos{0};
atomic<bool> repeat{false};
int playingFrom=0, playingTo=0,listenId=0;
ULONGLONG drainAt=0;
bool listening=false;
void listenCallback(ma_device*,void* dst,const void*,ma_uint32 frames){
    float* out=static_cast<float*>(dst);
    size_t at=playbackPos.load();
    const bool cycle=repeat.load();
    for(unsigned i=0;i<frames;i++){
        if(cycle && at>=sound.size())at=0;
        float s=at<sound.size()?sound[at++]*.34f:0;
        out[2*i]=out[2*i+1]=s;
    }
    playbackPos=at;
}
void silence(){
    if(listening) ma_device_uninit(&monitor);
    listening=false;drainAt=0;
}
void listen(int id,int a=-1,int b=-1){
    silence();
    if(!ready || choice(1)<0 || choice(1)>=int(devices[1].size()))
        throw Error{L"没有可用的输出。可继续切片，或返回演奏台选择耳机后试听。"};
    if(a<0){
        if(range()){a=start;b=finish;}
        else if(count()){a=current().begin;b=current().end;}
        else{a=0;b=length();}
    }
    if(a<0||b<=a||b>length())return;
    if(id==123){
        sound.assign(doc.audio.begin()+a,doc.audio.begin()+b);
        // A short de-click ramp also keeps loop wraparound quiet.
        float peak=.035f;
        for(auto s:sound) peak=max(peak,abs(s));
        for(int i=0;i<b-a;i++) sound[i]*=.62f/peak*min({1.f,i/96.f,(b-a-1-i)/96.f});
    }else{
        if(range()){
            auto cut=slices::selectRange(doc,a,b,slices::Selection::Solo).front();
            if(!valid(cut))throw Error{L"选区内没有稳定元音。请在框内选完整的一个字，再试听效果。"};
            // Audition a draft without changing its boundaries or the project.
            Project temp;
            temp.audio.assign(doc.audio.begin()+a,doc.audio.begin()+b);
            cut.begin-=a;cut.end-=a;cut.center-=a;
            temp.cuts.push_back(cut);
            sound=slices::audition(temp,0,220.f,articulationMode);
        }else{
            if(!count())return;
            sound=slices::audition(doc,selected,id==124?110.f:220.f,articulationMode);
        }
    }
    playingFrom=a;playingTo=b;listenId=id;
    playbackPos=0;
    auto cfg=ma_device_config_init(ma_device_type_playback);
    cfg.playback.pDeviceID=&devices[1][choice(1)].id;
    cfg.playback.format=ma_format_f32;cfg.playback.channels=2;
    cfg.sampleRate=SR;cfg.dataCallback=listenCallback;
    cfg.periodSizeInFrames=256;
    if(ma_device_init(&ctx,&cfg,&monitor)!=MA_SUCCESS)
        throw Error{L"无法试听，请返回演奏台更换输出设备。"};
    listening=true;
    if(ma_device_start(&monitor)!=MA_SUCCESS){
        silence();throw Error{L"无法启动试听，请检查声卡。"};
    }
    if(range()) info=L"回车加入切片，会替换与选区重叠的片段。只想用这一个字，点「只取这段」。";
    else info=L"单击片段试听，拖动框选。滚轮缩放，空格播放或停止，S 在光标处拆分。";
}
void show(bool value){
    silence();
    if(value && live && !recording()){stop();resume=true;}
    if(!value && resume){
        resume=false;
        connect();
        if(live)message=mode==2?L"声卡已恢复，纯效果监听已开启，下一次拨弦从首字开始。":
                               L"声卡已恢复。点「纯效果」开始监听。";
    }
    visible=value;SetFocus(win);
    buttons.clear();hover=-1;refresh();
}
// Cache maxima for the overview and long recordings. Unaligned edges are
// scanned from the source, so zooming retains sample-accurate detail.
vector<float> peaks;
float loudest=0;
void cache(){
    peaks.assign((length()+63)/64,0.f);loudest=.001f;
    for(int i=0;i<length();i++){
        float a=abs(doc.audio[i]);peaks[i/64]=max(peaks[i/64],a);loudest=max(loudest,a);
    }
}
float amplitude(int a,int b){
    float p=0;
    while(a<b && a%64)p=max(p,abs(doc.audio[a++]));
    while(a+64<=b){p=max(p,peaks[a/64]);a+=64;}
    while(a<b)p=max(p,abs(doc.audio[a++]));
    return p;
}
void open(const fs::path& path){
    silence();
    auto fresh=slices::load(path,gap,true);
    doc=move(fresh);title=path.filename().wstring();cache();
    undo.clear();redo.clear();fit();focus(0);
    info=count()?L"已识别 "+to_wstring(count())+L" 片。单击试听，拖动框选想要的声音。满意后可直接应用到演奏。":
        L"未得到 1–16 个可用切片。请在波形上拖选人声，选择「只取这段」或「选区分字」。";
    if(doc.clipped)info=L"录音接近满幅。如有破音，请降低录音电平。";
    if(doc.channelFallback)info=L"左右声道相位抵消，已选用能量较强的一侧。请核对试听。";
}
void choose(bool writing){
    wchar_t path[MAX_PATH]{};
    OPENFILENAMEW dlg{};
    dlg.lStructSize=sizeof(dlg);dlg.hwndOwner=win;dlg.lpstrFile=path;dlg.nMaxFile=MAX_PATH;
    dlg.lpstrFilter=writing?L"Vocoooder 切片工程 (*.vcs)\0*.vcs\0":
        L"WAV 或切片工程 (*.wav, *.vcs)\0*.wav;*.vcs\0";
    dlg.lpstrDefExt=writing?L"vcs":L"wav";
    dlg.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(writing?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(writing){
        if(!GetSaveFileNameW(&dlg)) return;
        if(_wcsicmp(fs::path(path).extension().c_str(),L".vcs")) throw Error{L"请保存为 .vcs 工程，以免覆盖原 WAV。"};
        slices::save(doc,path);
        info=L"已保存音频、切片和延音位置。下次点「打开 WAV」也可以打开这个 .vcs 工程。";
    }else if(GetOpenFileNameW(&dlg)) open(path);
}
void drop(const fs::path& path){
    if(recording()||sim||playing||busy()||drag){
        message=L"请先结束录音或回放，再导入 WAV。";refresh();return;
    }
    show(true);
    try{open(path);}catch(const Error& e){info=e.why;}catch(...){info=L"打开失败，请检查 WAV 文件。";}
    refresh();
}
void activate(slices::Bank bank){
    custom=move(bank);
    slotCount=custom.count;note=0;activeName=title;
    message=L"已应用 "+to_wstring(slotCount)+L" 片。连接声卡后点「纯效果」，每次拨弦前进一片。";
}
void tick(){
    if(listening){
        if(playbackPos.load()>=sound.size() && !repeat){
            if(!drainAt)drainAt=GetTickCount64()+80;
            if(GetTickCount64()>=drainAt)silence();
        }else drainAt=0;
        refresh();
    }
    if(!busy())return;
    if(job.wait_for(chrono::milliseconds(0))==future_status::ready){
        try{activate(job.get());show(false);}
        catch(const Error& e){info=e.why;}
        catch(...){info=L"制作失败，已保留原演奏音色。";}
    }
    refresh();
}
void commit(slices::Selection op){
    if(!range())return;
    auto cuts=slices::selectRange(doc,start,finish,op,gap);
    int idx=0;
    while(idx+1<int(cuts.size()) && cuts[idx].begin<start)++idx;
    remember();doc.cuts=move(cuts);focus(idx);
    info=L"已更新，共 "+to_wstring(count())+L" 片。原音保留，可继续框选，Ctrl+Z 撤销。";
}
void run(int id){
    if(busy()||drag||id<100)return;
    if(id==128){repeat=!repeat.load();return;}
    if((id==127 || id==126) && listening){silence();info=L"已停止试听。";return;}
    silence();
    if(id==100)show(false);
    else if(id==101)choose(false);
    else if(id==102 && custom.count){
        custom={};slotCount=16;note=0;activeName.clear();
        message=L"已恢复内置 16 片。";show(false);
    }else if(id==103||id==104){
        static const vector<int> gaps{40,70,120,200,300};
        int i=int(find(gaps.begin(),gaps.end(),gap)-gaps.begin());
        gap=gaps[clamp(i+(id==104?1:-1),0,int(gaps.size())-1)];
        info=L"点「全部重切」按新间距重新分字。切得太碎就增大，两个字粘连就减小。";
    }else if(id==105){
        MessageBoxW(win,L"单击波形中的片段或编号即可试听。拖出一段，松手自动试听。空格重播或停止，L 循环。\n"
            L"回车加入选区，重叠片会被替换。「只取这段」仅保留此片。「选区分字」只在框选范围内按停顿自动切片。\n"
            L"单击后按 S 拆分。拖动绿色边缘裁剪，拖动金色标记改变延音位置。滚轮缩放，下方缩略图可导航。\n"
            L"Ctrl+Z 撤销，Ctrl+Y 重做。Esc 依次停止试听、取消选区、返回演奏。\n\n"
            L"单人干声，建议每字 250–500 ms，停顿 120–200 ms。支持 80 ms 至 60 s 的 WAV，每组最多 16 片。\n"
            L"应用只在本次运行生效。保存 VCS 工程可供下次打开。",
            L"切片台操作",MB_OK|MB_ICONINFORMATION);
    }else if(!loaded())return;
    else if(id>=200 && id<200+count()){focus(id-200);listen(123);}
    else if(id==127 || id==123)listen(123);
    else if(id==136)listen(123,0,length());
    else if(id==139 && range())listen(125);
    else if(id==129)commit(slices::Selection::ReplaceOverlaps);
    else if(id==130)commit(slices::Selection::Solo);
    else if(id==131)commit(slices::Selection::DetectInside);
    else if(id==132){clearRange();info=L"已取消选区。";}
    else if(id==133)fit();
    else if(id==134){
        if(range()) viewport((start+finish)/2,(finish-start)*3/2);
        else if(count())viewport((current().begin+current().end)/2,(current().end-current().begin)*3/2);
    }else if(id==110){
        auto cuts=slices::detect(doc.audio,gap);remember();doc.cuts=move(cuts);fit();focus(0);
        info=L"已按停顿重新分字。可撤销恢复之前的切片。";
    }else if(id==111||id==135){
        if(id==111)restore(undo,redo);else restore(redo,undo);
        info=id==111?L"已撤销。":L"已重做。";
    }else if(!count()||range())return;
    else if(id==112) choose(true);
    else if(id==113){
        for(int i=0;i<count();i++) if(!valid(doc.cuts[i])){
            focus(i);throw Error{L"第 "+number(i)+L" 片没有可靠元音。请拖动金色标记到稳定处，或删除这一片。"};
        }
        progress=0;
        job=async(launch::async,[]{return slices::render(doc,&progress);});
    }else if(id==114){
        auto c=current();
        if(count()>=16 || cursor-c.begin<slices::minimum || c.end-cursor<slices::minimum)
            throw Error{L"点波形选择切点，两侧各需至少 80 ms，最多 16 片。"};
        Cut a{c.begin,cursor},b{cursor,c.end};
        slices::analyze(doc.audio,a);slices::analyze(doc.audio,b);
        remember();current()=a;doc.cuts.insert(doc.cuts.begin()+selected+1,b);
        focus(selected);info=L"已拆分。请分别试听新片段，拖动边缘修正切点。";
    }else if(id==115 && selected+1<count()){
        Cut c{current().begin,doc.cuts[selected+1].end};
        slices::analyze(doc.audio,c);remember();current()=c;
        doc.cuts.erase(doc.cuts.begin()+selected+1);focus(selected);info=L"已与后一片合并。";
    }else if(id==116 && count()>1){
        remember();doc.cuts.erase(doc.cuts.begin()+selected);focus(selected);info=L"已移除这一片，原 WAV 保持不变。";
    }else if(id==117 || id==118){
        auto& c=current();
        int octave=clamp(c.octave+(id==117?-1:1),-1,1);
        double root=c.root*exp2(octave);
        if(root<75||root>950) throw Error{L"分析基频须在 75–950 Hz 内。"};
        remember();c.octave=octave;info=L"已修正采样的分析基频。实际演奏音高仍由吉他控制。";
    }else if(id==119){
        remember();current().octave=0;slices::analyze(doc.audio,current());info=L"已重新选择稳定的元音位置。";
    }else if(id>=123 && id<=125) listen(id);

}
void action(int id){
    try{run(id);}catch(const Error& e){info=e.why;}catch(...){info=L"操作未完成，原演奏音色已保留。";}
    refresh();
}
void key(int k){
    if(busy()||drag)return;
    if(k==VK_ESCAPE){action(listening?126:range()?132:100);return;}
    if(GetKeyState(VK_CONTROL)&0x8000){
        if(k=='Z')action(111);
        if(k=='Y')action(135);
        if(k=='S'&&!range()&&count())action(112);
        return;
    }
    if(k==VK_SPACE)action(127);
    if(k=='L')action(128);
    if(k==VK_RETURN&&range())action(129);
    if(k=='S'&&!range()&&count())action(114);
    if((k==VK_LEFT||k==VK_RIGHT)&&count())action(200+(selected+(k==VK_LEFT?count()-1:1))%count());
}
constexpr int leftX=46,width=988,top=167,bottom=335,mini=345;
int pos(int frame){return leftX+int(round((frame-lo)*double(width)/(hi-lo)));}
int frameAt(int x){return clamp(lo+int(round((x-leftX)*double(hi-lo)/width)),lo,hi);}
int overviewX(int frame){return leftX+int(round(frame*double(width)/length()));}
void wheel(int x,int y,int amount){
    if(!loaded()||busy()||drag||x<leftX||x>leftX+width||y<top-30||y>mini+32||!amount)return;
    int at=frameAt(x),span=clamp(int((hi-lo)*(amount>0?.65:1.54)),min(4800,length()),length());
    viewport(at+span/2-int((x-leftX)*double(span)/width),span);
    refresh();
}
int hitEdge(int x,int y){
    if(!range()&&!count())return 0;
    if(!range() && y<top+32 && abs(pos(current().center)-x)<10)return 3;
    if(abs(y-(top+bottom)/2)>22)return 0;
    if(abs(pos(range()?start:current().begin)-x)<=8)return range()?5:1;
    if(abs(pos(range()?finish:current().end)-x)<=8)return range()?6:2;
    return 0;
}
void updateDrag(int x){
    int at=frameAt(x);
    if(drag==7){
        int f=clamp(int((x-leftX)*double(length())/width),0,length());
        viewport(f,hi-lo);
    }else if(drag==4){
        if(abs(x-downX)>=3 || range()){
            start=min(anchor,at);finish=max(anchor,at);cursor=at;
        }
    }else if(drag==5)start=min(at,finish-1);
    else if(drag==6)finish=max(at,start+1);
    else if(drag>=1&&drag<=3){
        auto& c=current();
        if(drag==1)c.begin=clamp(at,selected?doc.cuts[selected-1].end:0,c.end-slices::minimum);
        if(drag==2)c.end=clamp(at,c.begin+slices::minimum,selected+1<count()?doc.cuts[selected+1].begin:length());
        c.center=clamp(drag==3?at:c.center,c.begin+slices::margin,c.end-slices::margin);
        cursor=clamp(cursor,c.begin,c.end);
    }
}
void finishDrag(int type){
    if(type==7)return;
    if(type<=3){
        auto& c=current();
        c.octave=0;slices::analyze(doc.audio,c,type==3?c.center:-1);
        info=L"已更新边界与延音。按空格试听。";return;
    }
    if(range()){
        if(finish-start<480){clearRange();info=L"选区太短，请拖动更长的一段。";return;}
        listen(123);
        if(finish-start<slices::minimum)info=L"这段可以试听。要制作切片，请将选区拉长至 80 ms 以上。";
        return;
    }
    clearRange();
    for(int i=0;i<count();i++){
        if(anchor>=doc.cuts[i].begin&&anchor<doc.cuts[i].end){
            selected=i;cursor=anchor;listen(123);return;
        }
    }
    cursor=anchor;
    if(anchor<length())listen(123,anchor,length());
}
bool mouse(int msg,int x,int y){
    if(!loaded()||busy())return false;
    bool horizontal=x>=leftX&&x<=leftX+width;
    bool wave=horizontal&&y>=top&&y<=bottom;
    bool overview=horizontal&&y>=mini&&y<=mini+30;
    if(!drag && msg==WM_MOUSEMOVE && (wave||overview)){
        SetCursor(LoadCursor(nullptr,overview?IDC_HAND:hitEdge(x,y)?IDC_SIZEWE:IDC_CROSS));
        if(hover!=-1){hover=-1;refresh();}
        return true;
    }
    if(msg==WM_LBUTTONDOWN && !drag){
        if(!wave&&!overview)return false;
        silence();
        anchor=frameAt(x);downX=x;
        drag=overview?7:hitEdge(x,y);
        if(!drag){drag=4;clearRange();cursor=anchor;}
        if(drag<=3)remember();
        if(drag==7)updateDrag(x);
        SetCapture(win);refresh();return true;
    }
    if(!drag)return false;
    if(msg==WM_MOUSEMOVE){updateDrag(x);refresh();}
    if(msg==WM_LBUTTONUP||msg==WM_CAPTURECHANGED){
        if(msg==WM_LBUTTONUP)updateDrag(x);
        int type=drag;drag=0;
        if(GetCapture()==win)ReleaseCapture();
        try{
            if(msg==WM_CAPTURECHANGED){
                if(type<=3)restore(undo,redo);
                if(type>=4&&type<=6)clearRange();
            }else finishDrag(type);
        }catch(const Error& e){info=e.why;}catch(...){info=L"未能完成操作。";}
        refresh();
    }
    return true;
}
using namespace desk;
void stripe(int x,int y,int w,int h,COLORREF c){
    if(w<=0||h<=0)return;
    RECT r=rect(x,y,w,h);
    r.right=max(r.right,r.left+1);r.bottom=max(r.bottom,r.top+1);
    SetDCBrushColor(dc,c);FillRect(dc,&r,HBRUSH(GetStockObject(DC_BRUSH)));
}
void waveform(){
    const bool draft=range(),have=count()>0;
    int a=draft?start:have?current().begin:0,b=draft?finish:have?current().end:0;
    int mid=(top+bottom)/2;
    COLORREF active=draft?aqua:lime;
    box(leftX,top,width,bottom-top,ink,6);
    int span=hi-lo;
    for(int j=0;j<=8;j++){
        int x=leftX+j*width/8;
        text(x-(j==8?95:j?48:0),top-27,95,23,fmt((lo+j*span/8)/double(SR),span<SR*8?2:1)+L" s",
            mist,12,500,j==8?DT_RIGHT:j?DT_CENTER:DT_LEFT);
        if(j&&j<8)stripe(x,top,1,bottom-top,edge);
    }
    for(int j=0;j<count();j++){
        auto& c=doc.cuts[j];
        int x=pos(max(lo,c.begin)),end=pos(min(hi,c.end));
        if(x>=end)continue;
        auto color=valid(c)?(j%2?lilac:aqua):red;
        stripe(x,top,end-x,bottom-top,tint(ink,color,.085f));
        stripe(x,top,1,bottom-top,tint(ink,color,.55f));
    }
    int left=pos(max(lo,a)),right=pos(min(hi,b));
    if(right>left)stripe(left,top,right-left,bottom-top,tint(ink,active,.16f));
    for(int j=-1;j<=1;j++)stripe(leftX,mid+j*39,width,1,j?RGB(36,44,58):RGB(58,70,89));
    for(int x=0;x<width;x+=2){
        int f=frameAt(leftX+x),g=frameAt(leftX+x+2);
        float p=amplitude(f,g)/loudest;
        int h=max(1,int(64*sqrt(p)));
        bool in=f>=a&&f<b;
        auto col=in?active:RGB(135,151,185);
        stripe(leftX+x,mid-h,1,2*h,tint(ink,col,.89f));
        if(h>1)stripe(leftX+x+1,mid-h/2,1,h,tint(ink,col,.68f));
    }
    for(int j=0;j<count();j++){
        auto& c=doc.cuts[j];int u=pos(max(c.begin,lo)),v=pos(min(c.end,hi));
        if(v-u<54)continue;
        bool on=!draft&&j==selected;
        text(u+11,bottom-24,42,20,number(j),!valid(c)?red:on?lime:muted,12,700);
    }
    if(have||draft)for(int f:{a,b})if(f>=lo&&f<=hi){
        int x=pos(f);
        stripe(x-1,top,2,bottom-top,active);
        box(x-6,mid-16,13,32,active,5);
        stripe(x,mid-7,1,14,ink);
    }
    if(have&&!draft&&current().center>=lo&&current().center<=hi){
        int x=pos(current().center);
        stripe(x,top+5,1,bottom-top-5,yellow);
        box(x-9,top,19,17,yellow,4);
        stripe(x-2,top+4,1,9,ink);stripe(x+2,top+4,1,9,ink);
    }
    int play=cursor;
    if(listening)play=playingFrom+int(playbackPos.load()*double(playingTo-playingFrom)/sound.size());
    if(play>=lo&&play<=hi&&(listening||!draft)){
        int x=pos(play);
        if(listening)stripe(x-1,top,3,bottom-top,fg);
        else for(int y=top+19;y<bottom-2;y+=7)stripe(x,y,1,4,fg);
    }
    box(leftX,mini,width,30,ink,5);
    int x1=overviewX(lo),x2=overviewX(hi);
    stripe(x1,mini,x2-x1,30,raised);
    for(int x=0;x<width;x+=3){
        int f=int(x*double(length())/width),g=min(length(),int((x+3.)*length()/width));
        int h=max(1,int(12*sqrt(amplitude(f,g)/loudest)));
        stripe(leftX+x,mini+15-h,min(2,width-x),2*h,(f>=a&&f<b)?active:mist);
    }
    if(hi-lo<length())for(int x:{x1,x2})stripe(x,mini,2,30,aqua);
    if(listening)stripe(overviewX(play),mini,2,30,fg);
}
void empty(){
    panelAt(24,82,1032,372);
    text(48,112,984,28,L"V O C A L    S A M P L E R",aqua,14,700,DT_CENTER);
    text(48,145,984,51,L"拖入 WAV，选出想弹的声音",fg,30,700,DT_CENTER);
    text(48,202,984,34,L"单人干声   ·   最长 60 秒   ·   每组 1 至 16 片",muted,16,500,DT_CENTER);
    for(int i=0;i<213;i++){
        float ph=i*.135f;
        int h=2+int(39*pow(abs(sin(ph*.41f)),1.7f)*(.28f+.72f*abs(cos(ph*2.7f))));
        box(62+i*4,291-h,3,2*h,tint(lilac,lime,i/212.f),1);
    }
    button(101,410,365,260,49,L"选择 WAV 或 VCS 工程",true,lime);
    const wchar_t* titles[]={L"录一条人声",L"听到满意再切",L"让吉他开口"};
    const wchar_t* one[]={L"每字约 250–500 ms",L"单击试听，拖选后自动播放",L"应用音色，连接声卡"};
    const wchar_t* two[]={L"字间留 120–200 ms 的停顿",L"按回车将选区加入切片",L"关闭硬件直通，点「纯效果」"};
    for(int i=0;i<3;i++){
        int x=24+350*i;
        panelAt(x,475,332,181);
        text(x+22,492,70,26,number(i),aqua,15,700);
        text(x+22,524,282,35,titles[i],fg,21,700);
        text(x+22,570,286,28,one[i],muted,15);
        text(x+22,599,286,28,two[i],muted,15);
    }
}
void draw(){
    const bool free=!busy(),draft=range(),has=count()>0;
    logo(true);
    button(105,773,19,118,38,L"操作指南",free);
    button(101,905,19,151,38,L"打开 WAV",free,lime);
    if(resume)text(688,18,80,38,L"已暂停",yellow,14,600,DT_CENTER);
    if(!loaded())empty();
    else{
        panelAt(24,82,1032,365);
        text(46,95,340,33,title,fg,18,700);
        text(390,95,212,33,fmt(length()/double(SR),2)+L" s    /    48 kHz",muted,14);
        button(134,606,95,123,32,draft?L"放大选区":L"放大当前片",free&&(has||draft));
        button(133,738,95,86,32,L"全览",free&&(hi-lo<length()));
        button(111,835,95,94,32,L"撤销",free&&!undo.empty());
        button(135,938,95,96,32,L"重做",free&&!redo.empty());
        waveform();
        button(127,46,390,150,39,listening?L"停止  ·  空格":draft?L"试听选区  ·  空格":L"试听  ·  空格",free,listening?yellow:aqua);
        button(128,205,390,79,39,L"循环",free,repeat?lilac:raised);
        button(136,293,390,90,39,L"听全段",free);
        int from=draft?start:has?current().begin:0,to=draft?finish:has?current().end:length();
        if(listening){
            text(401,390,232,39,(listenId==123?L"原声    ":listenId==124?L"110 Hz    ":L"220 Hz    ")+
                fmt(playbackPos.load()/double(SR),2)+L" / "+fmt(sound.size()/double(SR),2)+L" s",aqua,15,600);
        }else text(401,390,243,39,(draft?L"选区    ":has?L"切片    ":L"全段    ")+ms(to-from),draft?aqua:fg,16,600);
        text(640,390,394,39,seconds(from)+L"     –     "+seconds(to),muted,15,500,DT_RIGHT);
        panelAt(24,461,1032,195);
        if(draft){
            const bool enough=finish-start>=slices::minimum;
            int intersect=0;
            for(auto& c:doc.cuts)if(c.end>start&&c.begin<finish)intersect++;
            text(46,478,234,32,L"编辑选区",aqua,20,700);
            text(270,478,764,32,enough?L"加入后将替换 "+to_wstring(intersect)+L" 个重叠片段，保留其余片段。":L"选区至少 80 ms，请拖长一些。",
                 enough?muted:yellow,15,500,DT_RIGHT);
            button(139,46,525,190,48,L"试听效果   220 Hz",free&&enough,lilac);
            button(129,248,525,223,48,L"加入切片   /   Enter",free&&enough&&(count()-intersect<16),lime);
            button(130,483,525,164,48,L"只取这段",free&&enough);
            button(131,659,525,164,48,L"选区分字",free&&enough);
            button(132,835,525,199,48,L"取消选区   /   Esc",free);
            text(46,590,988,35,L"「只取这段」保留一片。「选区分字」只从这段自动分出多个字。两者都会替换原列表，可撤销。",muted,15);
        }else{
            text(46,473,215,33,L"切片序列    "+to_wstring(count())+L" / 16",fg,18,700);
            text(270,473,270,33,L"停顿间距",muted,14,500,DT_RIGHT);
            button(103,556,473,34,32,L"−",free&&gap>40);
            text(593,473,78,32,to_wstring(gap)+L" ms",fg,14,600,DT_CENTER);
            button(104,675,473,34,32,L"+",free&&gap<300);
            button(110,720,473,126,32,L"全部重切",free);
            button(114,858,473,176,32,L"光标拆分   /   S",free&&has&&count()<16);
            for(int i=0;i<16;i++){
                int x=46+i*62;
                if(i<count()){
                    auto col=valid(doc.cuts[i])?i==selected?lime:raised:red;
                    button(200+i,x,517,56,40,number(i),free,col);
                    if(i==selected)box(x+8,559,40,2,lime,0);
                }else{
                    box(x,517,56,40,ink,7);text(x,517,56,40,number(i),RGB(75,85,106),14,500,DT_CENTER);
                }
            }
            if(has){
                auto& c=current();
                bool ok=valid(c);
                text(46,565,280,30,ok?L"第 "+number(selected)+L" 片     "+fmt(c.root*exp2(c.octave))+L" Hz":L"元音不稳，请调整金色标记",ok?fg:red,15,600);
                text(347,565,320,30,L"延音位置   "+ms(c.center-c.begin),yellow,14);
                text(648,565,386,30,L"光标   "+seconds(cursor)+L"      /      "+articulationNames[articulationMode],muted,14,500,DT_RIGHT);
                button(124,46,600,137,36,L"低音  110 Hz",free&&ok,lilac);
                button(125,192,600,137,36,L"中音  220 Hz",free&&ok,lilac);
                button(119,342,600,123,36,L"重选元音",free);
                button(117,474,600,93,36,L"降八度",free&&c.octave>-1&&c.root*exp2(c.octave-1)>=75);
                button(118,576,600,93,36,L"升八度",free&&c.octave<1&&c.root*exp2(c.octave+1)<=950);
                button(115,682,600,165,36,L"合并后一片",free&&selected+1<count());
                button(116,858,600,176,36,L"移除当前片",free&&count()>1);
            }else text(46,580,978,38,L"拖动上方波形，选取要做成音色的人声。",aqua,17,600,DT_CENTER);
        }
    }
    panelAt(24,671,1032,69);
    button(102,46,685,147,40,L"恢复内置音色",free&&custom.count);
    button(112,204,685,122,40,L"保存工程",free&&has&&!draft);
    if(busy()){
        int done=progress.load(),total=fixed::pitchLayers*count();
        box(362,702,463,7,raised,3);
        box(362,702,max(1,463*done/total),7,lime,3);
        text(832,686,202,40,L"制作中   "+to_wstring(done)+L" / "+to_wstring(total),lime,15,600,DT_RIGHT);
    }else{
        text(342,685,455,40,draft?L"请先加入选区，或按 Esc 取消。":L"应用仅本次有效。下次复用可保存工程。",muted,14,400,DT_RIGHT);
        button(113,815,685,219,40,L"应用到演奏   →",has&&!draft,lime);
    }
    status(info);
}
} // namespace editor
