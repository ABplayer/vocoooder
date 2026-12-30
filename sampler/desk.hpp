// SPDX-License-Identifier: GPL-2.0-only
// Shared controls for the two Windows sampler views. Paint in logical pixels.
#pragma once
namespace scene {
void panels(HDC target,View view){
    if(view==View::Home){
        glass(W-36+int(dx/zoom)-426,23-int(dy/zoom),426,54,17,154,52,target);
        return;
    }
    glass(365,14,350,51,16,141,54,target);
    glass(24,750,1032,33,12,176,0,target);
    auto card=[&](int x,int y,int w,int h){glass(x,y,w,h,18,215,45,target);};
    if(view==View::Desk){
        card(24,82,316,314);
        card(24,410,316,244);
        card(358,82,698,572);
        card(24,669,1032,71);
    }else{
        if(view==View::Empty){
            card(24,82,1032,372);
            for(int i=0;i<3;i++)card(24+350*i,475,332,181);
        }else{
            card(24,82,1032,365);
            card(24,461,1032,195);
        }
        card(24,671,1032,69);
    }
}
}
namespace desk {
constexpr COLORREF edge=RGB(83,74,66),ink=RGB(24,21,19),aqua=blue,
    lime=green,mist=RGB(188,175,162),lilac=violet;
COLORREF tint(COLORREF a,COLORREF b,float t){
    auto mix=[t](int a,int b){return int(a+(b-a)*t);};
    return RGB(mix(GetRValue(a),GetRValue(b)),mix(GetGValue(a),GetGValue(b)),mix(GetBValue(a),GetBValue(b)));
}
void line(int x,int y,int w,COLORREF c=edge){box(x,y,w,1,c,0);}
void mark(int x,int y,int w,int h,COLORREF c){
    POINT pt[]={{dx+px(x),dy+px(y)},{dx+px(x+w),dy+px(y+h/2)},{dx+px(x),dy+px(y+h)}};
    auto brush=CreateSolidBrush(c);auto prev=SelectObject(dc,brush);
    Polygon(dc,pt,3);SelectObject(dc,prev);DeleteObject(brush);
}
void logo(bool edit,bool free=true){
    scene::brand(27,17,!edit&&!live&&!playing&&!sim);
    text(227,18,109,44,L"" VOCO_VERSION,muted,13,500);
    scene::link(100,372,19,105,40,edit?L"返回演奏":L"演奏台",edit&&free,!edit);
    scene::link(90,479,19,126,40,live?L"暂停并切片":L"WAV 切片台",!edit&&!recording()&&!playing&&!sim,edit);
    scene::link(edit?105:2,605,19,104,40,L"操作指南",edit?free:!live&&!playing);
}
void heading(int x,int y,const wchar_t* index,const wchar_t* name){
    scene::type(x-4,y-3,32,34,index,23,500,true,DT_CENTER,yellow);
    text(x+31,y,220,28,name,fg,18,700);
}
void status(const wstring& s){
    box(35,763,6,6,yellow,3);
    text(52,750,989,32,s,fg,14);
}
wstring item(int c,int i){
    int n=int(SendMessageW(combos[c],CB_GETLBTEXTLEN,i,0));
    if(n<0) return L"—";
    wstring s(n+1,0);SendMessageW(combos[c],CB_GETLBTEXT,i,LPARAM(s.data()));s.resize(n);return s;
}
void option(int c,int x,int y,int w){
    bool editable=!live&&!playing&&!sim;
    if(editable) buttons.push_back({rect(x,y,w,34),60+c});
    box(x,y,w,34,editable&&hover==60+c?raised:ink,7);
    text(x+12,y,w-40,34,item(c,choice(c)),editable?fg:muted,14,500);
    for(int j=0;j<5;j++)box(x+w-22+j,y+15+j,10-j*2,1,mist,0);
}
void menu(int c){
    if(live||playing||sim)return;
    HMENU popup=CreatePopupMenu();
    int count=int(SendMessageW(combos[c],CB_GETCOUNT,0,0));
    for(int i=0;i<count;i++){
        auto s=item(c,i);
        for(size_t p=0;(p=s.find(L'&',p))!=wstring::npos;p+=2) s.insert(p,L"&");
        AppendMenuW(popup,MF_STRING|(choice(c)==i?MF_CHECKED:0),i+1,s.c_str());
    }
    POINT pt{dx+px(c==3?190:44),dy+px(c<2?195+c*63:322)};ClientToScreen(win,&pt);
    int pick=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,win,nullptr);
    DestroyMenu(popup);
    if(pick)SendMessageW(combos[c],CB_SETCURSEL,pick-1,0);
}
void scope(int c,int y){
    const COLORREF col[]={aqua,lilac,lime};
    const wchar_t *title[]={L"DRY",L"WET",L"OUT"},*sub[]={L"吉他干声",L"纯效果",L"监听输出"};
    float peak=peakHold[c],r=history.empty()?0:history.back().rms[c];
    if(!live && take && take->frames){
        peak=take->peaks[c];r=sqrt(take->energy[c]/take->frames);
    }
    text(383,y,53,25,title[c],col[c],15,700);
    text(436,y,145,25,sub[c],fg,14,500);
    text(584,y,445,25,L"PEAK  "+level(peak)+L"      RMS  "+level(r)+L"   dBFS",
        peak>=.9999f?red:muted,13,500,DT_RIGHT);
    box(383,y+30,648,58,ink,7);
    for(int j=1;j<12;j++)box(383+54*j,y+33,1,52,panel,0);
    line(388,y+59,637,raised);
    // RMS core within a translucent-looking peak envelope, four seconds wide.
    int n=int(history.size());
    for(int i=0;i<320;i++){
        int a=n-800+i*800/320,b=n-800+(i+1)*800/320;
        float p=0,m=0;
        for(int j=max(a,0);j<b;j++){p=max(p,history[j].peak[c]);m=max(m,history[j].rms[c]);}
        if(p<1.e-4f) continue;
        int h=max(1,int(26*sqrt(min(1.f,p))));
        int k=max(1,int(26*sqrt(min(1.f,m))));
        box(387+i*2,y+59-h,2,2*h,tint(ink,col[c],.46f),0);
        box(387+i*2,y+59-k,2,2*k,col[c],0);
    }
    int filled=int(72*clamp((db(peak)+60.f)/60.f,0.f,1.f));
    for(int j=0;j<72;j++) box(383+j*9,y+93,7,3,j>=filled?raised:j>69?red:j>63?yellow:col[c],0);
}
wstring nameOfNote(){
    if(!(pitch>0))return L"—";
    int midi=round(69+12*log2(pitch/440.));
    const wchar_t* notes[]={L"C",L"C#",L"D",L"D#",L"E",L"F",L"F#",L"G",L"G#",L"A",L"A#",L"B"};
    return wstring(notes[(midi%12+12)%12])+to_wstring(midi/12-1);
}
void draw(){
    logo(false);
    box(738,35,7,7,live||playing?lime:mist,4);
    text(755,20,170,36,playing?L"回放  "+durationText(played.load()):
        live?(ctx.backend==ma_backend_wasapi?L"WASAPI   48 kHz":L"WinMM   48 kHz"):L"声卡未连接",live?lime:muted,14,600);
    button(scene::toHome,932,19,124,38,L"返回首页",!live&&!playing&&!sim);
    heading(44,98,L"01",L"音频设备");
    text(44,131,270,23,L"吉他输入",muted,14);
    text(44,194,270,23,L"耳机 / 音箱输出",muted,14);
    text(44,257,136,23,L"输入通道",muted,14);
    text(190,257,138,23,L"请求缓冲",muted,14);
    option(0,44,158,276);option(1,44,221,276);option(2,44,284,130);option(3,190,284,130);
    button(3,44,337,82,39,L"刷新",!live&&!playing);
    button(4,136,337,184,39,live?L"断开声卡":L"连接声卡",!playing&&!recording(),live?raised:fg);
    heading(44,425,L"02",L"监听");
    auto label=wstring(automatic?L"自动门限":L"固定门限");
    if(live)label+=L"  "+fmt(thresholdDB,0)+L" dB";
    button(26,157,423,163,32,label,!playing,automatic?aqua:raised);
    button(10,44,466,104,34,L"静音",!playing,mode==0?yellow:raised);
    button(12,156,466,164,34,L"纯效果   100%",!playing,mode==2?lime:raised);
    param(20,511,automatic?L"门限基准":L"触发门限",to_wstring(gateDB)+L" dB");
    text(44,556,57,34,L"发音",muted);
    for(int i=0;i<3;i++) button(50+i,108+i*72,556,67,34,articulationNames[i],!playing,articulationMode==i?lilac:raised);
    param(24,601,L"监听音量",to_wstring(volumeDB)+L" dB");
    heading(382,98,L"03",L"实时信号");
    text(530,98,364,29,custom.count?to_wstring(slotCount)+L" 片   /   "+activeName:
        wstring(L"内置 16 片     /     ")+(articulationMode==2?L"18 音区":L"4 音区"),muted,14,500,DT_RIGHT);
    if(live)button(5,913,96,118,33,L"回到首字");
    else button(scene::importFile,913,96,118,33,L"导入 WAV",!playing,fg);
    box(382,141,649,84,ink,10);
    text(398,146,158,24,L"输入音高",mist,13);
    text(398,170,79,41,nameOfNote(),lime,27,700);
    text(471,174,106,39,pitch?fmt(pitch)+L" Hz":L"Hz",muted,15,500);
    text(584,146,85,24,L"当前音节",mist,13);
    int index=note>0?(note-1)%slotCount:-1;
    text(675,146,88,24,(index<0?L"—":to_wstring(index+1))+wstring(L" / ")+to_wstring(slotCount),fg,14,600,DT_RIGHT);
    for(int j=0;j<slotCount;j++){
        int x=584+180*j/slotCount, h=j==index?28:14;
        box(x,190-h/2,max(2,180/slotCount-3),h,j==index?lime:j<index?RGB(68,108,86):raised,2);
    }
    auto drops=studio?studio->dropped.load():0;
    text(792,146,138,24,L"处理峰值 / 5 ms",mist,13);
    text(792,171,132,38,fmt(maxUs/1000,3)+L" ms",maxUs>5000?red:fg,18,600);
    text(941,146,82,24,L"队列丢块",mist,13);
    text(941,171,82,38,to_wstring(drops),drops?red:fg,20,600);
    for(int c=0;c<3;c++) scope(c,235+c*110);
    button(6,382,583,169,46,recording()?L"停止并保存":L"开始录音",live,red);
    if(recording())box(567,602,9,9,tint(red,panel,.35f+.32f*sin(GetTickCount64()*.009)),5);
    scene::type(585,583,161,46,durationText(take?take->frames:0).c_str(),23,600,false,DT_LEFT,recording()?red:fg);
    text(740,583,286,46,recording()?L"REC    /    同步录制三轨":L"48 kHz     /     24 bit     /     WAV",muted,15,600,DT_RIGHT);
    heading(44,690,L"04",L"对比回放");
    const wchar_t* names[]={L"播放干声",L"播放效果",L"播放输出"};
    for(int c=0;c<3;c++)button(30+c,208+c*141,685,128,38,playing&&playTrack==c?L"停止回放":names[c],
        take&&take->frames&&!recording(),playing&&playTrack==c?colors[c]:raised);
    button(7,746,685,128,38,L"更改目录",!live&&!playing);
    button(8,890,685,140,38,L"打开录音目录",!recording());
    status(message);
}
}
