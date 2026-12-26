// SPDX-License-Identifier: GPL-2.0-only
// Included only by the Windows sampler. GDI, device selection and application
// state are shared with desktop/main.cpp. Draft edits never mutate a live bank.
#pragma once
namespace editor {
using slices::Cut;
using slices::Project;
using slices::Error;
Project doc;
wstring title, info=L"把一条 WAV 拖到窗口，或点「打开 WAV」。整个过程在电脑本地完成。";
int selected=0, cursor=-1, gap=70, drag=0, lo=0, hi=0;
bool visible=false;
vector<vector<Cut>> undo;
future<slices::Bank> job;
atomic<int> progress{0};
bool busy(){return job.valid();}
bool loaded(){return !doc.cuts.empty();}
int count(){return int(doc.cuts.size());}
Cut& current(){return doc.cuts.at(selected);}
wstring ms(int frames){return fmt(frames/48.,0)+L" ms";}
wstring number(int i){return (i<9?L"0":L"")+to_wstring(i+1);}
void refresh(){InvalidateRect(win,nullptr,FALSE);}
void remember(){
    if(undo.size()>=48) undo.erase(undo.begin());
    undo.push_back(doc.cuts);
}
void focus(int i){
    selected=clamp(i,0,count()-1);
    auto& c=current();
    int pad=max(2400,(c.end-c.begin)/5);
    lo=max(0,c.begin-pad);
    hi=min(int(doc.audio.size()),c.end+pad);
    cursor=(c.begin+c.end)/2;
}
bool valid(const Cut& c){
    auto root=c.root*exp2(c.octave);
    return c.usable() && root>=75 && root<=950;
}

ma_device monitor{};
slices::Audio sound;
atomic<size_t> playbackPos{0};
bool listening=false;
void listenCallback(ma_device*,void* dst,const void*,ma_uint32 frames){
    float* out=static_cast<float*>(dst);
    size_t at=playbackPos.load();
    for(unsigned i=0;i<frames;i++){
        float s=at<sound.size()?sound[at++]*.34f:0;
        out[2*i]=out[2*i+1]=s;
    }
    playbackPos=at;
}
void silence(){
    if(listening) ma_device_uninit(&monitor);
    listening=false;
}
void listen(int id){
    if(!ready || choice(1)<0 || choice(1)>=int(devices[1].size()))
        throw Error{L"请先返回主界面，刷新并选择耳机或声卡输出。"};
    auto& c=current();
    if(id==123){
        sound.assign(doc.audio.begin()+c.begin,doc.audio.begin()+c.end);
        float peak=.001f;
        for(auto s:sound) peak=max(peak,abs(s));
        for(auto& s:sound) s*=.62f/peak;
    }else sound=slices::audition(doc,selected,id==124?98.f:196.f);
    playbackPos=0;
    auto cfg=ma_device_config_init(ma_device_type_playback);
    cfg.playback.pDeviceID=&devices[1][choice(1)].id;
    cfg.playback.format=ma_format_f32;cfg.playback.channels=2;
    cfg.sampleRate=SR;cfg.dataCallback=listenCallback;
    if(ma_device_init(&ctx,&cfg,&monitor)!=MA_SUCCESS)
        throw Error{L"无法试听，请返回主界面更换输出设备。"};
    listening=true;
    if(ma_device_start(&monitor)!=MA_SUCCESS){
        silence();throw Error{L"无法启动试听，请检查声卡。"};
    }
    info=L"试听第 "+number(selected)+L" 片  ·  "+(id==123?L"原声":id==124?L"低音 98 Hz":L"中音 196 Hz");
}
void show(bool value){
    silence();visible=value;
    for(auto combo:combos) ShowWindow(combo,value?SW_HIDE:SW_SHOW);
    buttons.clear();hover=-1;
    refresh();
}
void open(const fs::path& path){
    silence();
    auto fresh=slices::load(path,gap);
    doc=move(fresh);title=path.filename().wstring();
    undo.clear();focus(0);
    info=L"已载入 "+to_wstring(count())+L" 片。选中编号试听，检查每片是否只有一个字，再应用到演奏。";
    if(doc.clipped) info=L"原文件有接近满幅的采样点。若听到破音，请降低录音电平后重录。";
    if(doc.channelFallback) info=L"左右声道相位抵消，已选择能量较强的一侧。请核对试听。";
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
    if(live||sim||playing||busy()||drag){
        message=L"请先结束回放或录音并断开声卡，再导入 WAV。";refresh();return;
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
    if(listening && playbackPos.load()>=sound.size()){silence();refresh();}
    if(!busy()) return;
    if(job.wait_for(chrono::milliseconds(0))==future_status::ready){
        try{activate(job.get());show(false);}
        catch(const Error& e){info=e.why;}
        catch(...){info=L"制作失败，请检查音频。原演奏音色已保留。";}
    }
    refresh();
}
void run(int id){
    if(busy() || drag || id<100) return;
    silence();
    if(id==100) show(false);
    else if(id==101) choose(false);
    else if(id==102 && custom.count){
        custom={};slotCount=16;note=0;activeName.clear();
        message=L"已恢复内置 16 片。";show(false);
    }else if(id==103 || id==104){
        static const vector<int> gaps{40,70,120,200,300};
        int i=int(find(gaps.begin(),gaps.end(),gap)-gaps.begin());
        gap=gaps[clamp(i+(id==104?1:-1),0,int(gaps.size())-1)];
        info=loaded()?L"点「重新切片」使用新的间距。切得太碎就增大，两个字粘连就减小。":
                      L"已调整分隔间距，打开 WAV 时自动使用。";
    }else if(id==105){
        MessageBoxW(win,L"用手机或麦克风录一个人，依次读或唱几个字。无需特定声线或绝对音高。\n"
            L"每字建议 250–500 ms，元音平稳保持至少 100 ms，字间安静 120–200 ms。\n"
            L"不加伴奏、和声或混响。优先单声道 48 kHz、PCM 16 或 24 位。\n\n"
            L"程序按停顿切片，不会识别歌词。切错时拖动边缘，或点波形设置切点再拆分。\n"
            L"把黄线拖到稳定元音。红色编号表示需要修正或删除。\n"
            L"试听原声和两种音高后，点「应用到演奏」。下次复用请先保存 .vcs 工程。",
            L"录音与切片建议",MB_OK|MB_ICONINFORMATION);
    }else if(!loaded()) return;
    else if(id>=200 && id<200+count()) focus(id-200);
    else if(id==110){
        auto cuts=slices::detect(doc.audio,gap);
        remember();doc.cuts=move(cuts);focus(0);
        info=L"已按安静间距重新切片。可用「撤销」恢复上次编辑。";
    }else if(id==111 && !undo.empty()){
        doc.cuts=move(undo.back());undo.pop_back();focus(selected);info=L"已撤销上一步编辑。";
    }else if(id==112) choose(true);
    else if(id==113){
        for(int i=0;i<count();i++) if(!valid(doc.cuts[i])){
            focus(i);throw Error{L"第 "+number(i)+L" 片没有可靠元音。请拖动黄线到稳定处，或删除这一片。"};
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
        focus(selected);info=L"已拆分。请分别试听新片段，拖动绿色边缘修正切点。";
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
    else if(id==126) info=L"已停止试听。";
}
void action(int id){
    try{run(id);}catch(const Error& e){info=e.why;}catch(...){info=L"操作未完成，原演奏音色已保留。";}
    refresh();
}
constexpr int leftX=46,width=988;
int detailX(int frame){return leftX+int((frame-lo)*double(width)/(hi-lo));}
int detailFrame(int x){return clamp(lo+int((x-leftX)*double(hi-lo)/width),lo,hi);}
bool mouse(int msg,int x,int y){
    if(!loaded()||busy()) return false;
    auto& c=current();
    if(msg==WM_LBUTTONDOWN){
        if(x<leftX || x>leftX+width) return false;
        if(y>=161 && y<=243){
            int frame=int(double(x-leftX)*doc.audio.size()/width);
            int nearest=0,distance=INT_MAX;
            for(int i=0;i<count();i++){
                auto& a=doc.cuts[i];
                int dist=abs(frame-clamp(frame,a.begin,a.end));
                if(dist<distance){distance=dist;nearest=i;}
            }
            silence();focus(nearest);refresh();return true;
        }
        if(y<382||y>486) return false;
        silence();
        if(abs(x-detailX(c.center))<=9) drag=3;
        else if(abs(x-detailX(c.begin))<=10) drag=1;
        else if(abs(x-detailX(c.end))<=10) drag=2;
        else {cursor=clamp(detailFrame(x),c.begin,c.end);refresh();return true;}
        remember();SetCapture(win);return true;
    }
    if(!drag) return false;
    if(msg==WM_MOUSEMOVE){
        int at=detailFrame(x);
        if(drag==1) c.begin=clamp(at,selected?doc.cuts[selected-1].end:0,c.end-slices::minimum);
        if(drag==2) c.end=clamp(at,c.begin+slices::minimum,selected+1<count()?doc.cuts[selected+1].begin:int(doc.audio.size()));
        c.center=clamp(drag==3?at:c.center,c.begin+slices::margin,c.end-slices::margin);
        cursor=clamp(cursor,c.begin,c.end);refresh();
    }else if(msg==WM_LBUTTONUP || msg==WM_CAPTURECHANGED){
        int moved=drag;drag=0;ReleaseCapture();
        c.octave=0;slices::analyze(doc.audio,c,moved==3?c.center:-1);
        if(moved!=3) focus(selected);
        info=L"已更新切片，点「试听原声」和「中音」检查发音。";refresh();
    }
    return true;
}

void waveform(int y,int h,int begin,int end,bool detail){
    box(leftX,y,width,h,bg,6);
    auto& c=current();
    auto pos=[&](int f){return leftX+int((f-begin)*double(width)/(end-begin));};
    int a=pos(c.begin),b=pos(c.end);
    box(a,y,max(1,b-a),h,RGB(29,67,60),0);
    if(!detail) for(auto& part:doc.cuts)
        box(pos(part.begin),y,1,h,raised,0);
    float peaks[width]={},largest=.002f;
    for(int x=0;x<width;x++){
        int start=begin+int(double(x)*(end-begin)/width);
        int finish=begin+int(double(x+1)*(end-begin)/width);
        for(int j=start;j<finish;j++) peaks[x]=max(peaks[x],abs(doc.audio[j]));
        largest=max(largest,peaks[x]);
    }
    for(int x=0;x<width;x++){
        int mid=y+h/2,v=max(1,int((h/2-6)*peaks[x]/largest));
        box(leftX+x,mid-v,1,2*v,leftX+x>=a&&leftX+x<b?green:RGB(90,118,134),0);
    }
    if(detail){
        if(abs(pos(cursor)-pos(c.center))>5) box(pos(cursor),y+4,1,h-8,fg,0);
        for(int edge:{a,b}){
            box(edge-1,y,3,h,green,0);
            box(edge-5,y+h/2-11,11,22,green,3);
        }
        box(pos(c.center)-1,y,3,h,yellow,0);box(pos(c.center)-7,y,15,9,yellow,2);
    }
}
void draw(){
    const bool have=loaded(),free=!busy();
    text(28,16,550,45,L"音色编辑器    /    WAV",fg,26,700);
    button(105,609,22,136,38,L"录音建议",free);
    button(100,756,22,139,38,L"返回演奏",free);
    button(101,906,22,150,38,L"打开 WAV",free,green);
    box(24,80,1032,236,panel);
    text(46,94,450,31,have?title:L"01    准备一条人声录音",fg,18,700);
    text(498,94,130,31,L"分隔间距",muted,14,500,DT_RIGHT);
    button(103,642,94,36,32,L"−",free&&gap>40);
    text(683,94,82,32,to_wstring(gap)+L" ms",fg,15,600,DT_CENTER);
    button(104,770,94,36,32,L"+",free&&gap<300);
    button(110,820,94,113,32,L"重新切片",free&&have);
    button(111,945,94,89,32,L"撤销",free&&!undo.empty());
    if(have){
        text(46,129,580,26,fmt(doc.audio.size()/double(SR),2)+L" 秒   /   "+to_wstring(count())+L" 片     选择编号或点击总览中的片段",muted,14);
        text(655,129,379,26,L"绿色为当前片    ·    红色需调整",muted,14,400,DT_RIGHT);
        waveform(161,82,0,int(doc.audio.size()),false);
        for(int i=0;i<count();i++)
            button(200+i,46+i*62,257,55,41,number(i),free,!valid(doc.cuts[i])?red:i==selected?green:raised);
        box(24,329,1032,247,panel);
        auto& c=current();
        text(46,339,390,34,L"第 "+number(selected)+L" 片     "+ms(c.end-c.begin)+L"     "+fmt(c.begin/double(SR),3)+L" – "+fmt(c.end/double(SR),3)+L" s",fg,17,600);
        text(438,339,596,34,L"拖动绿色边缘裁剪    /    黄线选元音    /    单击波形设切点",muted,14,400,DT_RIGHT);
        waveform(382,104,lo,hi,true);
        text(46,491,285,26,L"延音位置  "+ms(c.center-c.begin),yellow,14);
        text(343,491,250,26,L"切点  "+ms(cursor-c.begin),muted,14);
        wstring hint=!valid(c)?L"元音不稳定，请移黄线或删片":c.end-c.begin<7200?L"片段偏短，建议试听":c.end-c.begin>48000?L"片段较长，请确认是否连字":c.stableMs<80?L"稳定部分较短，请试听":L"已找到稳定元音";
        text(600,491,434,26,hint,valid(c)?(hint==L"已找到稳定元音"?green:yellow):red,14,600,DT_RIGHT);
        button(114,46,524,125,35,L"在切点拆分",free&&count()<16);
        button(115,181,524,125,35,L"合并后一片",free&&selected+1<count());
        button(116,316,524,94,35,L"删除片段",free&&count()>1);
        button(119,422,524,107,35,L"重选元音",free);
        text(553,524,240,35,L"分析基频  "+fmt(c.root*exp2(c.octave))+L" Hz",fg,15,600,DT_RIGHT);
        button(117,805,524,109,35,L"降低八度",free&&c.octave>-1&&c.root*exp2(c.octave-1)>=75);
        button(118,925,524,109,35,L"升高八度",free&&c.octave<1&&c.root*exp2(c.octave+1)<=950);
        box(24,590,1032,73,panel);
        text(46,607,120,38,L"试听当前片",fg,17,600);
        button(123,180,607,156,38,L"试听原声",free,blue);
        button(124,348,607,164,38,L"低音   98 Hz",free&&valid(c),violet);
        button(125,524,607,164,38,L"中音   196 Hz",free&&valid(c),violet);
        button(126,702,607,96,38,L"停止",listening);
        text(809,607,225,38,listening?L"正在试听":L"使用演奏页的输出设备",muted,14,400,DT_RIGHT);
    }else{
        text(46,153,988,56,L"拖入 WAV 文件，自动按停顿切片",green,24,700,DT_CENTER);
        text(46,214,988,36,L"也能打开之前保存的 .vcs 音色工程    /    所有音频在本地处理",muted,16,400,DT_CENTER);
        box(24,332,1032,321,panel);
        text(48,354,930,40,L"第一次试录，先用三个字",fg,22,700);
        text(48,411,930,33,L"一个人清唱或朗读「啦、咿、呜」，每个字保持 250–500 ms，字间留 120–200 ms 安静。",fg,17);
        text(48,451,930,33,L"建议单声道 48 kHz、PCM 16 或 24 位。避免伴奏、混响、耳语和多人说话。",muted,16);
        text(48,511,930,33,L"02    听切片和延音，必要时修正边缘与元音位置。可保存为 .vcs 工程供下次复用。",fg,17);
        text(48,561,930,33,L"03    应用到演奏，连接声卡，点「纯效果」。每次拨弦前进一片，最后一片后回到第一片。",fg,17);
    }
    button(102,24,686,151,44,L"恢复内置音色",free&&custom.count);
    button(112,187,686,140,44,L"保存工程",free&&have);
    if(busy()){
        int done=progress.load();
        box(365,705,430,7,raised,0);
        box(365,705,max(1,430*done/(4*count())),7,green,0);
        text(805,686,240,44,L"正在制作  "+to_wstring(done)+L" / "+to_wstring(4*count()),green,17,600,DT_RIGHT);
    }else{
        text(343,686,464,44,L"应用只在本次运行生效，复用请先保存工程。",muted,14,400,DT_RIGHT);
        button(113,833,686,223,44,L"应用到演奏  →",have,green);
    }
    text(28,746,1026,34,info,fg,15);
}
} // namespace editor
