// SPDX-License-Identifier: GPL-2.0-only
// AppKit controls are owned by the window. Only PortAudio's callback touches process().
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include "session.hpp"
#include <portaudio.h>
#include <cstdio>
#include <vector>

static mac::Session session;
static PaStream* stream=nullptr;
static bool initialized=false;
static std::vector<int> inputs,outputs;
static NSWindow* window;
static NSButton *linkButton,*monitorButton,*recordButton,*chooseButton,*restoreButton,*refreshButton;
static NSPopUpButton *inputMenu,*outputMenu,*channelMenu,*styleMenu,*gapMenu;
static NSSlider* volume;
static NSTextField *statusLine,*signalLine,*bankLine,*volumeLabel;
static NSString* pendingName;
static fs::path recordings;

static int callback(const void* in,void* out,unsigned long n,const PaStreamCallbackTimeInfo*,
                    PaStreamCallbackFlags,void*){
    session.process(static_cast<const float*>(in),static_cast<float*>(out),int(n));
    return paContinue;
}
static NSString* str(const std::string& s){return [NSString stringWithUTF8String:s.c_str()];}
static NSColor* rgb(double r,double g,double b,double a=1.){
    return [NSColor colorWithCalibratedRed:r green:g blue:b alpha:a];
}
static void message(NSString* text){[statusLine setStringValue:text];}

@interface SignalView : NSView
@end
@implementation SignalView
- (void)drawRect:(NSRect)area {
    (void)area;
    [rgb(.09,.075,.065,.94) setFill];
    [[NSBezierPath bezierPathWithRoundedRect:[self bounds] xRadius:14 yRadius:14] fill];
    NSColor* inks[]={rgb(.68,.82,.90),rgb(.89,.74,.96),rgb(.72,.87,.76)};
    for(int c=0;c<3;c++){
        NSBezierPath* bars=[NSBezierPath bezierPath];
        [bars setLineWidth:2.0];
        for(size_t j=0;j<240;j++){
            double level=session.history[c][(session.offset+j)%240];
            double x=14+3.15*j,y=143-54*c,h=std::clamp(std::sqrt(level)*23.,.45,23.);
            [bars moveToPoint:NSMakePoint(x,y-h)];
            [bars lineToPoint:NSMakePoint(x,y+h)];
        }
        [inks[c] setStroke];[bars stroke];
    }
}
@end
static SignalView* scope;
static NSTextField* label(NSView* parent,NSString* name,int x,int y,int w,int size){
    auto* v=[NSTextField labelWithString:name];
    [v setFrame:NSMakeRect(x,y,w,size+11)];
    [v setFont:[NSFont systemFontOfSize:size]];[v setTextColor:[NSColor whiteColor]];
    [parent addSubview:v];return v;
}
static NSButton* button(NSView* parent,id target,NSString* name,SEL action,int x,int y,int width){
    auto* v=[NSButton buttonWithTitle:name target:target action:action];
    [v setFrame:NSMakeRect(x,y,width,34)];[parent addSubview:v];return v;
}
static NSPopUpButton* menu(NSView* parent,int x,int y,int width){
    auto* v=[[NSPopUpButton alloc] initWithFrame:NSMakeRect(x,y,width,30) pullsDown:NO];
    [parent addSubview:v];[v release];return v;
}
static void update(){
    bool live=stream!=nullptr,busy=session.building.valid(),rec=session.recording();
    for(auto* m:{inputMenu,outputMenu,channelMenu,gapMenu})[m setEnabled:!live&&!busy];
    [refreshButton setEnabled:!live&&!busy];
    [chooseButton setEnabled:!live&&!busy];
    [restoreButton setEnabled:!busy&&!live&&session.bank.count>0];
    [linkButton setEnabled:!busy&&!inputs.empty()&&!outputs.empty()];
    [linkButton setTitle:live?@"断开声卡":@"连接声卡"];
    [monitorButton setEnabled:live];
    [monitorButton setTitle:live&&session.audio->mode==2?@"静音":@"纯效果监听"];
    [recordButton setEnabled:live];
    [recordButton setTitle:rec?@"停止并保存":@"开始录音"];
}
static void disconnect(){
    if(!stream)return;
    Pa_StopStream(stream);Pa_CloseStream(stream);stream=nullptr;
    session.audio->publish();
    bool ok=session.poll();
    if(!session.finish())ok=false;
    session.audio.reset();
    message(ok?@"已断开声卡，录音已停止。":@"写入失败，请检查磁盘空间和文件夹权限。");
    update();
}
@interface StudioDelegate : NSObject <NSApplicationDelegate>
@end
@implementation StudioDelegate
- (void)scan:(id)sender{
    (void)sender;
    if(stream)return;
    if(initialized)Pa_Terminate();
    initialized=Pa_Initialize()==paNoError;
    inputs.clear();outputs.clear();
    [inputMenu removeAllItems];[outputMenu removeAllItems];
    for(int i=0;initialized&&i<Pa_GetDeviceCount();i++){
        const auto* d=Pa_GetDeviceInfo(i);
        if(!d)continue;
        auto* name=[NSString stringWithFormat:@"%d   %s",i+1,d->name];
        if(d->maxInputChannels){
            inputs.push_back(i);[inputMenu addItemWithTitle:name];
            if(i==Pa_GetDefaultInputDevice())[inputMenu selectItemAtIndex:inputs.size()-1];
        }
        if(d->maxOutputChannels>=2){
            outputs.push_back(i);[outputMenu addItemWithTitle:name];
            if(i==Pa_GetDefaultOutputDevice())[outputMenu selectItemAtIndex:outputs.size()-1];
        }
    }
    message(inputs.empty()||outputs.empty()?@"请接入声卡并刷新，需要单声道或立体声输入和立体声输出。":
        @"将吉他接到 Hi-Z，选择声卡并关闭硬件直通。连接后先检查干声电平，再开启监听。");
    update();
}
- (void)connect:(id)sender{
    (void)sender;
    if(stream){disconnect();return;}
    if(session.building.valid())return;
    size_t a=[inputMenu indexOfSelectedItem],b=[outputMenu indexOfSelectedItem];
    if(a>=inputs.size()||b>=outputs.size())return;
    auto* src=Pa_GetDeviceInfo(inputs[a]);
    auto* dst=Pa_GetDeviceInfo(outputs[b]);
    if(!src||!dst){message(@"设备已改变，请刷新。");return;}
    int channels=std::min(2,src->maxInputChannels),chosen=int([channelMenu indexOfSelectedItem]);
    if(chosen>=channels){message(@"该输入仅有通道 1。");return;}
    PaStreamParameters in={inputs[a],channels,paFloat32,src->defaultLowInputLatency,nullptr};
    PaStreamParameters out={outputs[b],2,paFloat32,dst->defaultLowOutputLatency,nullptr};
    session.prepare(channels,chosen);
    session.audio->gain=int([volume integerValue]);
    session.audio->style=int([styleMenu indexOfSelectedItem]);
    PaStream* candidate=nullptr;
    auto e=Pa_OpenStream(&candidate,&in,&out,SR,256,paNoFlag,callback,nullptr);
    if(e==paNoError){
        e=Pa_StartStream(candidate);
        if(e!=paNoError)Pa_CloseStream(candidate);
    }
    if(e!=paNoError){
        session.audio.reset();
        message([NSString stringWithFormat:@"连接失败，检查麦克风权限和 48 kHz 格式。%s",Pa_GetErrorText(e)]);
        return;
    }
    stream=candidate;
    message(@"已连接，监听静音。请戴耳机，调低音量后点「纯效果监听」。");
    update();
}
- (void)monitor:(id)sender{
    (void)sender;
    if(!stream)return;
    bool muted=session.audio->mode==0;
    session.audio->mode=muted?2:0;
    message(muted?@"正在监听纯效果，干声仅用于检测与录制。":@"已静音，干声和纯效果仍可录制。");
    update();
}
- (void)settings:(id)sender{
    (void)sender;
    int gain=int([volume integerValue]);
    [volumeLabel setStringValue:[NSString stringWithFormat:@"监听音量   %d dB",gain]];
    if(stream){session.audio->gain=gain;session.audio->style=int([styleMenu indexOfSelectedItem]);}
}
- (void)rewind:(id)sender{
    (void)sender;
    if(stream){session.audio->rewind=true;message(@"下次拨弦从第一个音节开始。");}
    else message(@"连接声卡后从第一个音节开始。");
}
- (void)record:(id)sender{
    (void)sender;
    if(!stream)return;
    if(session.recording()){
        message(session.finish()?@"已保存干声、纯效果、监听输出和报告。":@"保存失败，请检查磁盘。");
    }else message(session.start(recordings)?@"正在录制三轨，最长 60 分钟。":@"无法创建录音，请检查目录权限。");
    update();
}
- (void)folder:(id)sender{
    (void)sender;
    std::error_code ec;
    fs::create_directories(recordings,ec);
    if(ec||![[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:str(recordings.string())]])
        message(@"无法打开 ~/Music/Vocoooder。");
}
- (void)load:(id)sender{
    (void)sender;
    if(stream||session.building.valid())return;
    NSOpenPanel* panel=[NSOpenPanel openPanel];
    [panel setAllowedFileTypes:@[@"wav",@"vcs"]];
    [panel setAllowsMultipleSelection:NO];
    if([panel runModal]!=NSModalResponseOK)return;
    NSString* path=[[panel URL] path];
    if(!path)return;
    [pendingName release];pendingName=[[path lastPathComponent] copy];
    const int gaps[]={40,70,120,200,300};
    try{session.load([path fileSystemRepresentation],gaps[[gapMenu indexOfSelectedItem]]);}
    catch(...){message(@"无法启动音色制作。");}
    update();
}
- (void)restore:(id)sender{
    (void)sender;
    if(stream||session.building.valid())return;
    session.bank={};[bankLine setStringValue:@"合成示例    /    16 片"];
    message(@"已恢复内置合成音色。");update();
}
- (void)tick:(id)sender{
    (void)sender;
    if(session.building.valid()){
        if(!session.ready()){
            message([NSString stringWithFormat:@"正在分析并制作 18 音区采样，已完成 %d 个分区。",session.progress.load()]);
            return;
        }
        try{
            session.bank=session.building.get();
            [bankLine setStringValue:[NSString stringWithFormat:@"%@    /    %d 片",pendingName,session.slots()]];
            message(@"音色已应用。连接声卡后，每次拨弦触发下一个音节。");
        }catch(const slices::Error& e){
            NSString* why=[[NSString alloc] initWithBytes:e.why.data() length:e.why.size()*sizeof(wchar_t)
                                               encoding:NSUTF32LittleEndianStringEncoding];
            message(why?:@"请检查 WAV，或在 Windows 编辑后打开 VCS。");[why release];
        }catch(...){message(@"制作失败，已保留上次音色。");}
        update();
    }
    if(!stream)return;
    if(Pa_IsStreamActive(stream)!=1){disconnect();message(@"音频流已中断，请检查声卡并刷新。");return;}
    bool was=session.recording();
    if(!session.poll())message(@"录音写入失败，请检查剩余空间。");
    else if(was&&!session.recording())message(@"已达到 60 分钟录音上限。");
    if(was!=session.recording())update();
    [signalLine setStringValue:[NSString stringWithFormat:
        @"%.1f Hz       音节  %d / %d       队列丢块  %u       %@  %.1f s",
        double(session.pitch),session.note?(session.note-1)%session.slots()+1:0,session.slots(),
        session.audio->dropped.load(),session.recording()?@"REC":@"录音",session.take?session.take->frames/double(SR):0.]];
    [scope setNeedsDisplay:YES];
}
- (void)applicationDidFinishLaunching:(NSNotification*)notification{
    (void)notification;
    recordings=fs::path([NSHomeDirectory() fileSystemRepresentation])/"Music"/"Vocoooder";
    window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,960,640)
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    [window setTitle:@"Vocoooder Studio   /   " VOCO_VERSION];
    [window setAppearance:[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua]];
    [window setReleasedWhenClosed:NO];
    auto* base=[window contentView];
    auto* image=[[NSImageView alloc] initWithFrame:[base bounds]];
    [image setImage:[[[NSImage alloc] initWithContentsOfFile:
        [[NSBundle mainBundle] pathForResource:@"pavilion" ofType:@"jpg"]] autorelease]];
    [image setImageScaling:NSImageScaleAxesIndependently];[base addSubview:image];[image release];
    auto* panel=[[NSView alloc] initWithFrame:NSMakeRect(24,22,912,594)];
    [panel setWantsLayer:YES];
    [[panel layer] setBackgroundColor:[rgb(.105,.088,.071,.86) CGColor]];
    [[panel layer] setCornerRadius:20];
    [base addSubview:panel];[panel release];
    label(panel,@"Vocoooder",26,530,228,32);
    label(panel,@"GUITAR    /    VOCAL SAMPLER     •     48 kHz",250,535,370,13);
    button(panel,self,@"录音目录",@selector(folder:),736,532,150);
    label(panel,@"吉他输入",28,487,232,14); label(panel,@"输入通道",291,487,102,14);
    label(panel,@"音箱或耳机输出",424,487,270,14);
    inputMenu=menu(panel,22,453,258);channelMenu=menu(panel,285,453,126);
    [channelMenu addItemWithTitle:@"1   /   左"];[channelMenu addItemWithTitle:@"2   /   右"];
    outputMenu=menu(panel,418,453,310);
    refreshButton=button(panel,self,@"刷新设备",@selector(scan:),736,451,150);
    label(panel,@"音色",28,409,60,14);
    bankLine=label(panel,@"合成示例    /    16 片",93,409,306,14);
    label(panel,@"分字间隔",424,409,94,14);
    gapMenu=menu(panel,505,408,96);
    for(int gap:{40,70,120,200,300})[gapMenu addItemWithTitle:[NSString stringWithFormat:@"%d ms",gap]];
    [gapMenu selectItemAtIndex:1];
    chooseButton=button(panel,self,@"导入 WAV / VCS",@selector(load:),604,405,152);
    restoreButton=button(panel,self,@"恢复内置",@selector(restore:),757,405,129);
    styleMenu=menu(panel,22,358,145);
    [styleMenu addItemWithTitle:@"原版"];[styleMenu addItemWithTitle:@"字头"];[styleMenu addItemWithTitle:@"清晰"];
    [styleMenu selectItemAtIndex:2];[styleMenu setTarget:self];[styleMenu setAction:@selector(settings:)];
    button(panel,self,@"回到首字",@selector(rewind:),170,356,126);
    volumeLabel=label(panel,@"监听音量   −12 dB",318,360,162,14);
    volume=[NSSlider sliderWithValue:-12 minValue:-48 maxValue:0 target:self action:@selector(settings:)];
    [volume setFrame:NSMakeRect(467,361,252,24)];[panel addSubview:volume];
    monitorButton=button(panel,self,@"纯效果监听",@selector(monitor:),736,356,150);
    label(panel,@"DRY",28,292,66,16);label(panel,@"WET",28,238,66,16);label(panel,@"OUT",28,184,66,16);
    scope=[[SignalView alloc] initWithFrame:NSMakeRect(97,159,786,178)];[panel addSubview:scope];
    signalLine=label(panel,@"等待输入",28,112,545,15);
    linkButton=button(panel,self,@"连接声卡",@selector(connect:),585,107,147);
    recordButton=button(panel,self,@"开始录音",@selector(record:),736,107,150);
    statusLine=label(panel,@"",28,55,848,15);
    label(panel,@"单音演奏    ·    WAV 自动切片    ·    三轨 24 bit 录音    ·    ~/Music/Vocoooder",28,18,850,12);
    [self scan:nil];
    [window center];[window makeKeyAndOrderFront:nil];
    [[NSApplication sharedApplication] activateIgnoringOtherApps:YES];
    [NSTimer scheduledTimerWithTimeInterval:.04 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)app{(void)app;return YES;}
- (void)applicationWillTerminate:(NSNotification*)n{
    (void)n;disconnect();if(initialized)Pa_Terminate();[pendingName release];
}
@end
int main(){
    @autoreleasepool{
        NSApplication* app=[NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        NSMenu* menuBar=[NSMenu new];
        NSMenuItem* item=[NSMenuItem new];[menuBar addItem:item];
        NSMenu* commands=[NSMenu new];
        [commands addItemWithTitle:@"退出 Vocoooder" action:@selector(terminate:) keyEquivalent:@"q"];
        [item setSubmenu:commands];[app setMainMenu:menuBar];
        StudioDelegate* delegate=[StudioDelegate new];
        [app setDelegate:delegate];[app run];[delegate release];
    }
    return 0;
}
