#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#include "core/TaskCatalog.h"
#include "tasks/Guidance.h"
#include "core/TaskRunner.h"
#include "core/Connectivity.h"
#include "platform/Com.h"
#include "platform/EventLog.h"
#include "platform/FileCleaner.h"
#include "ui/Console.h"
#include "ui/Layout.h"
#include <iostream>
#include <format>
#include "ui/MainWindow.h"
#include <commctrl.h>
#include <algorithm>
#include "tasks/Servicing.h"
#include "tasks/ToolSupport.h"
#include "platform/Process.h"
#include "platform/Paths.h"
#include "tasks/Tasks.h"
#include <set>
#include <fstream>
#include <stdexcept>
using namespace kf;
void Check(bool pass, const char *name) {
    std::cout << (pass ? "PASS " : "FAIL ") << name << std::endl;
    if (!pass)
        throw std::runtime_error(name);
}
RunSnapshot Wait(TaskRunner &runner) {
    auto last = size_t(-1);
    while (true) {
        auto s = runner.Snapshot();
        if (s.position != last) {
            std::cout << "step " << s.position << "/" << s.total << std::endl;
            last = s.position;
        }
        if (!s.running)
            return s;
        Sleep(100);
    }
}

void Capture(const ui::Canvas &canvas, const char *name, int height = ui::layout::kCanvasHeight) {
    std::ofstream file(name, std::ios::binary);
    file << "P6\n" << canvas.Width() * 2 << " " << height * 2 << "\n255\n";
    for (int y = 0; y < height * 2; ++y)
        for (int x = 0; x < canvas.Width() * 2; ++x) {
            auto p = canvas.Pixel(x / 2, y / 2);
            if (!p.a)
                p = ui::Hex(0x101318);
            file.put(p.r).put(p.g).put(p.b);
        }
}

namespace kf::ui {
struct FrameCheck {
    static void Tick(MainWindow& w) { w.Frame(); }
    static HWND Owner(MainWindow& w) { return w.window_; }
    static void Save(MainWindow& window, const char* name) {
        window.Frame();
        const auto width = window.art_.Width() * window.scale_;
        const auto height = window.art_.Height() * window.scale_;
        std::ofstream image(name,std::ios::binary);
        image << "P6\n" << width << " " << height << "\n255\n";
        for (int i=0; i<width*height; ++i) {
            auto pixel=window.bits_[i];
            if (!(pixel>>24)) pixel=0x101318;
            image.put(static_cast<char>(pixel>>16)).put(static_cast<char>(pixel>>8)).put(static_cast<char>(pixel));
        }
    }
};
}

int main(int argc, char **argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--hold") {
        std::cout << std::string(80, 'R') << std::endl;
        Sleep(1250);
        return 17;
    }
    const ComApartment com(COINIT_APARTMENTTHREADED);
    if (argc == 2 && std::string_view(argv[1]) == "--read-update-history") {
        for (const auto& issue : servicing::RecentIssues())
            std::cout << std::hex << issue.code << std::dec << " attempts=" << issue.attempts
                      << " keyed=" << !issue.event.updateId.empty() << std::endl;
        return 0;
    }
    Connectivity net;
    TaskDefinition fake[] = {
        {{.label = "SFC CHK", .repairs = {"DISM FIX", "SFC FIX"}},
         [](TaskContext &) { return TaskOutcome::Warning("TEST").WithRepair(); }},
        {{.label = "RESTORE", .page = TaskPage::Fix}, [](TaskContext &) { return TaskOutcome::Failed("PROTECTION OFF"); }},
        {{.label = "DISM FIX", .page = TaskPage::Fix}, [](TaskContext &) { return TaskOutcome::Ok("MOCK"); }},
        {{.label = "SFC FIX", .page = TaskPage::Fix}, [](TaskContext &) { return TaskOutcome::Ok("MOCK"); }},
        {{.label = "SMART"}, [](TaskContext &) { return TaskOutcome::Failed("BACKUP NOW"); }},
        {{.label = "DISK FIX", .page = TaskPage::Fix}, [](TaskContext &) { return TaskOutcome::Ok("MOCK"); }},
        {{.label = "TEMP", .page = TaskPage::Clean}, [](TaskContext &) { return TaskOutcome::Ok("MOCK"); }}};
    unsigned last = 0;
    for (auto [code,name] : guide::codes) {
        auto g = guide::Crash(code);
        if (code<=last || name.empty() || name!=g.detail || g.arabic.empty() || g.english.empty()) return 66;
        last=code;
    }
    Check(std::size(guide::codes)>=552,"stop code dictionary and bilingual coverage");
    Check(guide::Name(0x1ca)=="SYNTHETIC_WATCHDOG_TIMEOUT" &&
          guide::Parse(L"0x000001ca (0x123, 0x456)")==0x1ca && guide::Parse(L"458",true)==0x1ca &&
          guide::Parse(L"0",true)==0 && !guide::Parse(L"0xFFFF00001") &&
          guide::Crash(0xf0abcdef).title.find("F0ABCDEF")!=std::string::npos,"hex, decimal and unknown fallback");
    TaskRunner mock(fake, net);
    Check(!mock.Start({}) && !mock.Start({99}), "invalid selection");
    Check(mock.AutoRepair(),"auto repair on by default");
    mock.SetAutoRepair(false);
    Check(mock.Start({0, 0}),"explicit scan only");
    auto r = Wait(mock);
    Check(r.total == 1 && r.repairsAdded == 0, "deduplication and scan only");
    mock.SetAutoRepair(true);
    mock.Start({0});
    r = Wait(mock);
    Check(r.statuses[1]==TaskStatus::Warning && !r.skipped && r.statuses[2]==TaskStatus::Ok &&
          r.statuses[3]==TaskStatus::Warning && r.summaries[3]=="CHECK AGAIN", "failed restore continues both repairs");
    mock.Start({1,2,4,5,6});
    r = Wait(mock);
    Check(r.skipped==1 && r.statuses[5]==TaskStatus::Skipped && r.statuses[2]==TaskStatus::Ok &&
          r.statuses[6]==TaskStatus::Ok, "failed SMART blocks only disk fix");
    fake[4].run=[](TaskContext&){return TaskOutcome::Warning("DRIVE WARN");};
    mock.Start({0,4,5});
    r=Wait(mock);
    Check(!r.skipped && r.statuses[5]==TaskStatus::Ok,"SMART warning allows repairs");
    fake[1].run = [](TaskContext&) { return TaskOutcome::Ok("RESTORED"); };
    fake[2].run = [](TaskContext&) { return TaskOutcome::Failed("DISM FAIL"); };
    mock.Start({0});
    r = Wait(mock);
    Check(r.statuses[1]==TaskStatus::Ok && r.statuses[2]==TaskStatus::Failed && r.statuses[3]==TaskStatus::Warning && !r.skipped,
          "SFC continues after failed component repair");
    fake[0].run = [](TaskContext& ctx) {
        ctx.Finding(L"Report <test> \"quote\" & text");
        return TaskOutcome::Ok("CLEAN");
    };
    mock.Start({0,3});
    r = Wait(mock);
    Check(r.summaries[3]=="VERIFIED" && r.reportsReady, "successful repair verified");
    auto report = mock.LastLogPath();
    std::ifstream html(report.replace_extension(".html"));
    const std::string content((std::istreambuf_iterator<char>(html)),std::istreambuf_iterator<char>());
    Check(content.find("&lt;test&gt;")!=std::string::npos && content.find("<test>")==std::string::npos,"report escaping");
    fake[0].run = [](TaskContext& ctx) {
        WaitForSingleObject(ctx.CancelEvent(), 2000);
        return ctx.IsCancelled() ? TaskOutcome::Cancelled() : TaskOutcome::Failed("MISSED STOP");
    };
    mock.Start({0, 1});
    Check(!mock.Start({1}),"parallel run refused");
    mock.Cancel();
    r=Wait(mock);
    Check(r.skipped==2 && !r.failures,"cancel stops pending tasks");
    {
        static int stage = 0;
        TaskDefinition flow[] = {
            {{.label="DISM CHK", .repairs={"DISM FIX"}},[](TaskContext&) {
                if (stage==0) { ++stage; return TaskOutcome::Warning("REPAIRABLE").WithRepair(); }
                return stage++==4 ? TaskOutcome::Ok("HEALTHY") : TaskOutcome::Failed("ORDER");
            }},
            {{.label="SHUTDOWN"},[](TaskContext& c) {
                c.Explain(guide::Shutdown(7));
                return stage++==1 ? TaskOutcome::Warning("7 UNCLEAN 30D") : TaskOutcome::Failed("ORDER");
            }},
            {{.label="RESTORE",.page=TaskPage::Fix},[](TaskContext&) {
                return stage++==2 ? TaskOutcome::Ok("POINT READY") : TaskOutcome::Failed("ORDER");
            }},
            {{.label="DISM FIX",.page=TaskPage::Fix},[](TaskContext&) {
                return stage++==3 ? TaskOutcome::Ok("REPAIRED") : TaskOutcome::Failed("ORDER");
            }}
        };
        TaskRunner automatic(flow,net);
        automatic.Start({0,1});
        auto result=Wait(automatic);
        Check(stage==5 && result.failures==0 && result.repairsAdded==2 && result.summaries[3]=="VERIFIED",
              "automatic flow: finish scans, restore, repair, verify despite past outages");
    }
    auto tasks = TaskCatalog();
    const std::set<std::string_view> defaults{"DISM CHK","SFC CHK","DISK","SMART","DRIVERS","BSOD","EVENTS",
        "VOLUMES","WU CHECK","REBOOT","TEMP","WIN TEMP","CRASHES","DNS","TIME","DEF UPD","DEF SCAN"};
    std::vector<size_t> routine;
    std::set<std::string_view> labels;
    std::vector<size_t> selection;
    for (size_t i = 0; i < tasks.size(); ++i) {
        const auto &info = tasks[i].info;
        if (!labels.insert(info.label).second || !tasks[i].run || info.helpArabic.empty() || info.helpEnglish.empty())
            return 2;
        if (info.routine != defaults.contains(info.label)) return 3;
        if (info.routine) {
            routine.push_back(i);
        }
        for (auto repair : info.repairs)
            if (!repair.empty() && repair != "DISM FIX" && repair != "SFC FIX" && repair != "DISK FIX" && repair != "DRV UPD")
                return 4;
        if (IsCheck(info))
            selection.push_back(i);
    }
    Check(routine.size()==17,"17 routine tasks including DISM CHK and SFC CHK");
    for (auto [name,target] : {std::pair{"DISK","DISK FIX"}, {"EVENTS","DISK FIX"}, {"DRIVERS","DRV UPD"}}) {
        auto scan=std::ranges::find_if(tasks,[&](auto& t){return t.info.label==name;});
        auto fix=std::ranges::find_if(tasks,[&](auto& t){return t.info.label==target;});
        Check(scan!=tasks.end() && fix!=tasks.end() && scan->info.repairs[0]==target && scan<fix,name);
        TaskDefinition linked[] = {*scan, fake[1], *fix};
        linked[0].run=[](TaskContext&){return TaskOutcome::Warning("TEST").WithRepair();};
        linked[2].info.needsInternet=false;
        linked[2].run=[](TaskContext& c){return c.Automatic()?TaskOutcome::Ok("QUEUED"):TaskOutcome::Failed("MANUAL");};
        TaskRunner link(linked,net);
        link.Start({0});
        auto result=Wait(link);
        Check(result.repairsAdded==2 && result.summaries[2]=="QUEUED",target);
    }
    for (int page=0;page<kPageCount;++page) {
        const auto rows=std::ranges::count_if(tasks,[&](const auto& task) {
            return static_cast<int>(task.info.page)==page && task.info.label.size()<=8;
        });
        Check(rows==(page==0 || page==1 ? 8 : 7),"all rows present");
    }
    std::cout << "catalog " << tasks.size() << std::endl;
    TaskRunner runner(tasks, net);
    runner.SetAutoRepair(false); // Never repair the guest during diagnostic tests.
    if (argc != 2)
        return 0;
    std::string mode = argv[1];
    bool threw = false;
    try {
        (void)QueryEvents(L"Nonexistent-KanonFix-Channel", L"*", 1);
    } catch (...) {
        threw = true;
    }
    Check(threw, "missing log is not healthy");
    if (mode == "--routine") {
        if (GetFileAttributesW(L"C:\\Users\\WDAGUtilityAccount")==INVALID_FILE_ATTRIBUTES) return 55;
        // Simulate all changes and scans. Never mark a real volume dirty during routine tests.
        std::vector<TaskDefinition> simulated(tasks.begin(),tasks.end());
        for (auto& t:simulated) {
            t.info.needsInternet=false;
            t.run=[](TaskContext&){return TaskOutcome::Ok("MOCK");};
        }
        TaskRunner full(simulated,net);
        Check(full.Start(routine),"routine starts");
        auto state=Wait(full);
        Check(state.reportsReady && !state.failures && state.total==17 && state.statuses[0]==TaskStatus::Ok &&
              state.statuses[1]==TaskStatus::Ok, "routine runs DISM CHK and SFC CHK");
        ui::Console view(tasks,runner,net);
        ui::MainWindow win(GetModuleHandleW(nullptr),view,runner);
        const auto owner=ui::FrameCheck::Owner(win);
        const auto thread=GetCurrentThreadId();
        const auto task=std::ranges::find_if(tasks,[](auto& t){return t.info.label=="WU FIX";});
        for (int choice : {IDCANCEL,101,102}) {
            Check(task!=tasks.end() && runner.Start({static_cast<size_t>(task-tasks.begin())}),"repair wizard starts");
            std::jthread respond([=]{
                for (int i=0;i<300;++i) {
                    auto box=FindWindowW(L"#32770",L"KanonFix - Windows Update Repair");
                    if (box && GetWindowThreadProcessId(box,nullptr)==thread && GetWindow(box,GW_OWNER)==owner) {
                        if (PostMessageW(box,TDM_CLICK_BUTTON,choice,0)) return;
                    }
                    Sleep(50);
                }
                ExitProcess(65);
            });
            while (runner.Snapshot().running) {
                ui::FrameCheck::Tick(win);
                Sleep(10);
            }
            respond.join();
            state=Wait(runner);
            const auto index=static_cast<size_t>(task-tasks.begin());
            if (choice==IDCANCEL) Check(state.skipped==1 && !state.failures,"repair wizard cancelled safely");
            if (choice==101) Check(state.warnings==1 && !state.guides.empty(),"recovery requires manual completion");
            if (choice==102) Check(state.summaries[index]=="NEED ISO",
                                  "missing media blocks DISM");
        }
    }
    if (mode == "--servicing") {
        {
            using namespace kf::tasks;
            Check(DiskScanResult(2).status==TaskStatus::Ok && DiskScanResult(2).summary=="NO PROBLEMS" &&
                  !DiskScanResult(2).repairNeeded && DiskScanResult(3).repairNeeded,"disk scan exit 2 and 3");
            std::vector<DiskVolume> disks{
                {L'C',LR"(\\?\Volume{first}\)",LR"(\Device\HarddiskVolume1)",0},
                {L'D',LR"(\\?\Volume{second}\)",LR"(\Device\HarddiskVolume10)",1}};
            auto resolves=[&](std::wstring_view input, bool sameBoot=true){
                auto v=ResolveDiskEvent(input, disks, sameBoot);
                return v?v->letter:L'?';
            };
            Check(resolves(L"Volume D: needs repair")==L'D' && resolves(L"القسم d:")==L'D' &&
                  resolves(LR"(\Device\HarddiskVolume10)")==L'D' && resolves(LR"(\\?\Volume{second}\)",false)==L'D',
                  "D letter, localized event, kernel path and GUID");
            Check(resolves(LR"(\Device\Harddisk1\DR1)")==L'D' && resolves(L"Disk 1",false)==L'?' &&
                  resolves(L"Disk 10")==L'?' && resolves(L"Disk 1 volume Z:")==L'?' && resolves(L"C: D:")==L'?',
                  "ambiguous or missing disk never defaults to Windows");
            disks.push_back({L'E',L"Volume{third}",L"HarddiskVolume3",1});
            Check(resolves(L"Disk 1")==L'?' && resolves(L"Disk 1 partition D:")==L'D',"multiple partitions require volume");
            TaskDefinition plan[]={
                {{.label="DISK",.repairs={"DISK FIX"}},[](TaskContext&){return DiskScanResult(3);}},
                {{.label="EVENTS",.repairs={"DISK FIX"}},[](TaskContext&){
                    auto o=TaskOutcome::Warning("EVENT").WithRepair();
                    o.volumes[L'D']=L"target";
                    return o;
                }},
                {{.label="DISK FIX",.page=TaskPage::Fix},[](TaskContext& c){
                    auto volumes=c.RepairVolumes();
                    return TaskOutcome::Ok(volumes.size()==1 && volumes.at(L'D')==L"target"?"D ONLY":
                        volumes.size()==2 && volumes.contains(paths::SystemDrive()[0]) && volumes.contains(L'D')?"BOTH":"WRONG");
                }}
            };
            TaskRunner t(plan,net);
            t.Start({1});
            Check(Wait(t).summaries[2]=="D ONLY","EVENTS repair targets D only");
            t.Start({0,1});
            auto both=Wait(t);
            Check(both.summaries[2]=="BOTH" && both.repairsAdded==1,"merge system scan and D without duplicates");
            plan[2].run=[](TaskContext& c){return ScheduleDiskRepair(c);};
            t.Start({1});
            Check(Wait(t).summaries[2]=="VOLUME CHANGED","reassigned target rejected before fsutil");
            TaskDefinition dism[]={
                {{.label="DISM CHK",.repairs={"DISM FIX"}},[](TaskContext&){return TaskOutcome::Warning("TEST").WithRepair();}},
                {{.label="DISM FIX",.page=TaskPage::Fix},[](TaskContext& c){
                    return AutomaticDismResult(c,static_cast<HRESULT>(0x800F081F));}}
            };
            TaskRunner repair(dism,net);
            repair.Start({0});
            auto source=Wait(repair);
            Check(source.statuses[1]==TaskStatus::Warning && source.summaries[1]=="NEED SOURCE" &&
                  !source.failures && !source.guides.empty(),"missing DISM source is actionable warning");
            dism[1].run=[](TaskContext& c){return AutomaticDismResult(c,E_ACCESSDENIED);};
            repair.Start({0});
            Check(Wait(repair).failures==1,"unrelated DISM errors remain failures");
        }
        {
            auto prompts=std::vector<TaskDefinition>(tasks.begin(),tasks.end());
            prompts[0].run=[](TaskContext& c) {
                if (c.Ask(PromptKind::Driver,L"First driver")!=IDCANCEL) return TaskOutcome::Failed("CANCEL");
                if (c.Ask(PromptKind::Driver,L"Next driver")!=IDNO) return TaskOutcome::Failed("SECOND");
                if (c.Ask(PromptKind::Iso,L"Test media")!=IDNO) return TaskOutcome::Failed("SOURCE");
                return TaskOutcome::Ok("PROMPTS");
            };
            TaskRunner dialogRunner(prompts,net);
            ui::Console display(prompts,dialogRunner,net);
            ui::MainWindow window(GetModuleHandleW(nullptr),display,dialogRunner);
            const auto owner=ui::FrameCheck::Owner(window);
            const auto thread=GetCurrentThreadId();
            std::jthread responses([=]{
                for (int n=0;n<3;++n) {
                    const auto title=n==2?L"KanonFix - Confirm source":L"KanonFix - Driver review";
                    bool sent=false;
                    for (int i=0;i<300;++i) {
                        auto box=FindWindowW(L"#32770",title);
                        if (box && GetWindowThreadProcessId(box,nullptr)==thread && GetWindow(box,GW_OWNER)==owner) {
                            SendMessageW(box,WM_COMMAND,n?IDNO:IDCANCEL,0);
                            sent=true;
                            Sleep(10);
                            break;
                        }
                        Sleep(25);
                    }
                    if (!sent) ExitProcess(66);
                }
            });
            dialogRunner.Start({0});
            while (dialogRunner.Snapshot().running) {
                ui::FrameCheck::Tick(window);
                Sleep(15);
            }
            responses.join();
            Check(dialogRunner.Snapshot().summaries[0]=="PROMPTS","owned driver and ISO dialogs on UI thread");
        }
        EventEntry failure{.id=20,.firstValue=L"0x800F081F",.updateId=L"one"};
        EventEntry success{.id=19,.updateId=L"one"};
        EventEntry different{.id=19,.updateId=L"two"};
        auto issues=servicing::Unresolved({different,failure,failure,success,failure});
        Check(issues.size()==1 && issues[0].attempts==2 && issues[0].code==0x800f081f,"same update consecutive failures");
        Check(servicing::Unresolved({success,failure}).empty(),"newer success clears failure");
        failure.updateId.clear();
        Check(servicing::Unresolved({failure,failure}).size()==2,"unknown IDs never grouped");
        using servicing::State;
        Check(servicing::Code(L"2148468767", L"")==0x800f081f &&
              servicing::Code(L"", L"error 0x800F081F.")==0x800f081f &&
              servicing::Code(L"", L"none")==0, "update event decoding");
        for (DWORD code : {0x800F081Fu,0x80070070u,0x80072EFDu,0x80240016u,0xFFFFFFFFu}) {
            auto g = servicing::Error(code);
            Check(!g.english.empty() && !g.arabic.empty(), "bilingual update guide");
        }
        std::cout << "guest servicing state " << static_cast<int>(servicing::Inspect()) << std::endl;
        TaskDefinition cases[] = {
            {{.label="GUARD"}, [](TaskContext& c){
                for (auto state : {State::Idle,State::Unknown,State::Restart}) {
                    auto result = servicing::Guard(c,state);
                    if (result.has_value()!=(state==State::Restart) || (result && result->status!=TaskStatus::Skipped))
                        return TaskOutcome::Failed("BAD GUARD");
                }
                return servicing::Guard(c,State::Idle).value_or(TaskOutcome::Ok("SAFE"));
            }},
            {{.label="WINSXS"}, [](TaskContext& c){
                c.SetDetail("WAITING FOR DISM");
                ProcessOptions options;
                options.cancelEvent = c.CancelEvent();
                options.finishOnCancel = true;
                options.onLine = [&c](auto){ c.SetDetail("READY"); };
                wchar_t path[MAX_PATH]{};
                GetModuleFileNameW(nullptr,path,MAX_PATH);
                auto p = RunProcess(std::wstring(L"\"") + path + L"\" --hold",options);
                return p.started && !p.cancelled && p.exitCode==17 ? TaskOutcome::Ok("DONE") : TaskOutcome::Failed("KILLED");
            }},
            {{.label="NEXT"}, [](TaskContext&){return TaskOutcome::Failed("UNEXPECTED");}}
        };
        TaskRunner trial(cases,net);
        Check(trial.Start({0,1,2}),"start guarded run");
        for (int i=0;i<100 && trial.Snapshot().detail!="READY";++i) Sleep(20);
        auto s=trial.Snapshot();
        Check(s.running && s.detail=="READY","child alive before cancellation");
        Check(s.cleanup && s.guides.size()==1 && s.statuses[0]==TaskStatus::Ok,"only pending restart defers WinSxS");
        Check(!s.Quiet(s.progressAt+299999) && s.Quiet(s.progressAt+300000) &&
              s.Elapsed(s.startedAt+10000)==10000,"live timer and five minute threshold");
        trial.Cancel();
        auto done=Wait(trial);
        Check(done.statuses[1]==TaskStatus::Ok && done.statuses[2]==TaskStatus::Cancelled &&
              done.elapsedMs>=1200 && done.Elapsed(999999)==done.elapsedMs,"servicing stop preserves child");
    }
    if (mode == "--sandbox-cleanup") {
        if (GetFileAttributesW(L"C:\\Users\\WDAGUtilityAccount")==INVALID_FILE_ATTRIBUTES) return 55;
        for (size_t i=0;i<tasks.size();++i) if (tasks[i].info.label=="WINSXS") {
            Check(runner.Start({i}),"start guest cleanup");
            const auto run=Wait(runner);
            std::cout<<"guest cleanup "<<StatusName(run.statuses[i])<<" "<<run.summaries[i]<<std::endl;
            std::cout<<runner.LastLogPath().string()<<std::endl;
            Check(run.finished && run.reportsReady && (run.statuses[i]==TaskStatus::Ok ||
                  ((run.statuses[i]==TaskStatus::Skipped || run.statuses[i]==TaskStatus::Failed) && !run.guides.empty())),
                  "guest cleanup result recorded");
        }
    }
    if (mode == "--sandbox-services") {
        // Only run this integration test in an isolated disposable Windows Sandbox.
        if (GetFileAttributesW(L"C:\\Users\\WDAGUtilityAccount") == INVALID_FILE_ATTRIBUTES)
            return 55;
        selection.clear();
        for (size_t i = 0; i < tasks.size(); ++i) {
            const auto name = tasks[i].info.label;
            if (name == "DNS" || name == "PRINT" || name == "FONT FIX" || name == "AUDIO")
                selection.push_back(i);
        }
        if (!runner.Start(selection))
            return 5;
        const auto result = Wait(runner);
        for (auto i : selection)
            std::cout << tasks[i].info.label << " " << StatusName(result.statuses[i]) << " " << result.summaries[i] << std::endl;
        Check(result.finished && result.reportsReady, "services completed");
    }
    if (mode == "--fixtures") {
        // Only delete files we create ourselves inside a new test directory.
        auto root =
            std::filesystem::temp_directory_path() / std::format(L"KanonFix-{}-{}", GetCurrentProcessId(), GetTickCount64());
        Check(std::filesystem::create_directory(root), "new test folder");
        std::ofstream(root / "new.txt") << "new";
        std::ofstream(root / "old.txt") << "old";
        std::filesystem::last_write_time(root / "old.txt", std::filesystem::file_time_type::clock::now() - std::chrono::days(60));
        CleanFilter filter;
        filter.minimumAge = std::chrono::hours(24);
        filter.shouldStop = [] { return true; };
        Check(DeleteContents(root, filter).filesDeleted == 0 && std::filesystem::exists(root / "old.txt"),
              "activity stops cleanup");
        filter.shouldStop = {};
        auto stats = DeleteContents(root, filter);
        Check(stats.filesDeleted == 1 && stats.bytesFreed == 3 && std::filesystem::exists(root / "new.txt") &&
                  !std::filesystem::exists(root / "old.txt"),
              "age filter preserves recent files");
        {
            const auto locked = root / "new.txt";
            UniqueHandle busy(CreateFileW(locked.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr));
            auto skipped = DeleteContents(root);
            Check(busy && skipped.filesSkipped==1 && !skipped.errors,"sharing violation logged without warning");
            skipped.RecordSkip(ERROR_ACCESS_DENIED);
            skipped.RecordSkip(ERROR_DISK_FULL);
            Check(skipped.errors==1 && skipped.firstError==ERROR_DISK_FULL,"access denied separated from real errors");
        }
        std::filesystem::remove(root / "new.txt");
        const auto memory = root / "MEMORY.DMP";
        std::ofstream(memory)<<"dump";
        Check(!DeleteSingleFile(memory,std::chrono::hours(720)).filesDeleted,"recent memory dump kept");
        std::filesystem::last_write_time(memory,std::filesystem::file_time_type::clock::now()-std::chrono::days(31));
        Check(DeleteSingleFile(memory,std::chrono::hours(720)).bytesFreed==4,"old memory dump removed");
        for (bool wide : {false,true}) {
            std::ofstream stream(memory,std::ios::binary);
            stream.write(wide?"PAGEDU64":"PAGEDUMP",8);
            stream.seekp(wide?0x38:0x28);
            DWORD code=0x1ca;
            stream.write(reinterpret_cast<const char*>(&code),4);
            stream.seekp(wide?0x40:0x2c);
            const std::uint64_t base=wide?0x100000000ULL:0;
            for (auto n=base+1;n<=base+4;++n) stream.write(reinterpret_cast<const char*>(&n),wide?8:4);
            stream.close();
            UniqueHandle handle(CreateFileW(memory.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr));
            tasks::KernelDump dump;
            Check(tasks::ReadKernelDump(handle.Get(),dump) && dump.code==code &&
                  dump.parameters==std::array<std::uint64_t,4>{base+1,base+2,base+3,base+4},
                  wide?"PAGEDU64 offsets":"PAGEDUMP offsets");
        }
        std::filesystem::remove(memory);
        const auto log=root/"CBS.log";
        {
            std::ofstream cbs(log);
            cbs<<"Cannot repair member file\n";
            cbs.seekp(9*1024*1024);
            cbs<<"[SR] Verify complete\n";
        }
        Check(tasks::SfcResult(log,0,L"found integrity violations")==tasks::SfcVerdict::Clean,"CBS tail takes precedence");
        Check(tasks::SfcResult(log,std::filesystem::file_size(log),L"found integrity violations")==tasks::SfcVerdict::ViolationsFound,
              "console fallback when no new log");
        std::filesystem::remove(log);
        for (auto name:{"Cache","Cache.old","Cache.old-123","Cache.old-keep"}) {
            std::filesystem::create_directory(root/name);
            std::ofstream(root/name/name)<<"test";
        }
        Check(tasks::MoveAside(root/"Cache") && std::filesystem::exists(root/"Cache.old"/"Cache") &&
              !std::filesystem::exists(root/"Cache.old-123") && std::filesystem::exists(root/"Cache.old-keep"),
              "one backup retained and unrelated directory spared");
        Check(RemoveTree(root/"Cache.old") && RemoveTree(root/"Cache.old-keep"),"fixture cleanup");
        std::filesystem::remove(root);
    }
    if (mode == "--release") {
        wchar_t module[MAX_PATH]{};
        GetModuleFileNameW(nullptr, module, MAX_PATH);
        auto exe = std::filesystem::path(module).parent_path() / L"KanonFix.exe";
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION pi{};
        Check(CreateProcessW(exe.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &pi) != FALSE,
              "start release");
        UniqueHandle process(pi.hProcess), thread(pi.hThread);
        WaitForInputIdle(process.Get(), 10000);
        const auto hwnd = FindWindowW(ui::MainWindow::kClassName, nullptr);
        DWORD pid{};
        GetWindowThreadProcessId(hwnd, &pid);
        Check(hwnd && pid == pi.dwProcessId, "release UI");
        RECT before{}, after{};
        GetWindowRect(hwnd, &before);
        PostMessageW(hwnd, WM_KEYDOWN, VK_TAB, 0);
        Sleep(1000);
        GetWindowRect(hwnd, &after);
        Check(after.bottom - after.top > before.bottom - before.top, "release tray");
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
        Check(WaitForSingleObject(process.Get(), 10000) == WAIT_OBJECT_0, "release closes");
    }
    if (mode == "--ui") {
        {
            auto simulated = std::vector<TaskDefinition>(tasks.begin(),tasks.end());
            simulated[6].run=[](TaskContext& c){
                c.Explain(guide::Crash(0x1ca));
                return TaskOutcome::Warning("1 BSOD 90D");
            };
            simulated[7].run=[](TaskContext& c){
                c.Explain(guide::Shutdown(7));
                return TaskOutcome::Warning("7 UNCLEAN 30D");
            };
            TaskRunner history(simulated, net);
            ui::Console screen(simulated, history, net);
            screen.Update(1);
            Check(screen.HitTest({218,110}).task==7,"shutdown hit area");
            history.Start({6,7});
            const auto result=Wait(history);
            Check(result.warnings==2 && result.guides.size()==2 && !result.repairsAdded && result.reportsReady,
                  "two independent warnings, no automatic changes");
            std::cout<<"guide report "<<history.LastLogPath().string()<<std::endl;
            screen.Update(2);
            screen.Update(3);
            Check(screen.GuideOpen() && screen.ArabicText(3).has_value(),"guide opens with Arabic");
            ui::Canvas guideCanvas(ui::layout::kCanvasWidth,ui::layout::kCanvasHeight);
            screen.Render(guideCanvas,3);
            ui::MainWindow guideWindow(GetModuleHandleW(nullptr),screen,history);
            ui::FrameCheck::Save(guideWindow,"crash.ppm");
            screen.ScrollDrawer(1);
            Check(screen.ArabicText(3)->text==result.guides[1].arabic,"next guide");
            screen.Render(guideCanvas,3);
            ui::FrameCheck::Save(guideWindow,"shutdown.ppm");
        }
        {
            auto simulated = std::vector<TaskDefinition>(tasks.begin(),tasks.end());
            size_t index=0;
            while (index<simulated.size() && simulated[index].info.label!="WINSXS") ++index;
            Check(index<simulated.size(),"component cleanup exists");
            simulated[index].run=[](TaskContext& c) {
                c.SetDetail("WAITING FOR DISM");
                WaitForSingleObject(c.CancelEvent(),5000);
                c.Explain(servicing::Error(0x800F081F));
                return TaskOutcome::Failed("DISM ERROR");
            };
            TaskRunner history(simulated,net);
            ui::Console screen(simulated,history,net);
            screen.Update(1);
            history.Start({index});
            Sleep(1100);
            screen.Update(3);
            Check(screen.IsBusy(),"component cleanup wait visible");
            ui::Canvas display(ui::layout::kCanvasWidth,ui::layout::kCanvasHeight);
            screen.Render(display,3);
            Capture(display,"waiting.ppm",156);
            history.Cancel();
            auto run=Wait(history);
            screen.Update(4);
            screen.Update(5);
            Check(run.guides.size()==1 && screen.GuideOpen() && screen.ArabicText(5).has_value(),"update guide visible");
            ui::MainWindow window(GetModuleHandleW(nullptr),screen,history);
            ui::FrameCheck::Save(window,"update.ppm");
        }
        runner.SetAutoRepair(true);

        ui::Console view(tasks, runner, net);
        ui::Canvas canvas(ui::layout::kCanvasWidth, ui::layout::kCanvasHeight);
        view.Update(1);
        view.Render(canvas, 1);
        Capture(canvas, "closed.ppm", 156);
        double time=1;
        for(int page=0;page<kPageCount;++page) {
            for(int row=0;row<(page==0 || page==1 ? 8 : 7);++row) {
                view.Press(ui::Control::ButtonB,time);
                view.Render(canvas,time+2);
                auto overlay=view.ArabicText(time+2);
                if(!overlay || overlay->text.empty()) return 15;
                view.Escape();
                view.Press(ui::Control::Down,time);
            }
            view.Press(ui::Control::Right,time);
        }
        Check(!runner.Snapshot().running,"51 help panels without starting a task");
        Check(view.DrawerHit({168, 138}) && !view.DrawerHit({168, 180}), "closed hit area");
        view.DrawerClick({168, 138});
        view.Update(1.21);
        Check(view.Reveal() >= 57 && view.Reveal() <= 60, "half-open");
        view.ToggleDrawer();
        view.Update(1.5);
        Check(!view.Reveal(), "mid-animation reversal");
        view.ToggleDrawer();
        view.Update(2);
        Sleep(1050);
        view.Update(3.1);
        view.Render(canvas, 3.1);
        Capture(canvas, "open.ppm");
        Check(view.Reveal() == 117 && view.DrawerHit({168, 180}), "open hit area");
        view.DrawerClick({125, 158});
        view.ScrollDrawer(1);
        view.Render(canvas, 3.2);
        Capture(canvas, "plan.ppm");
        view.Press(ui::Control::ButtonB, 3.3);
        view.Update(5.4);
        Check(view.ArabicText(5.4).has_value(), "Arabic help visible");
        view.Escape();
        view.Escape();
        view.Update(6.0);
        Check(view.Reveal() == 0 && !view.ArabicText(6.0), "Escape closes help then tray");
        view.SelectUpdateRepair();
        view.Update(7);
        view.Render(canvas,7);
        Capture(canvas,"wu-fix.ppm");
        Check(!view.IsBusy() && view.Expanded(),"selecting WU FIX opens plan only");
        view.SelectRoutine();
        view.ToggleDrawer();
        view.Update(8);
        ui::MainWindow win(GetModuleHandleW(nullptr), view, runner);
        Check(win.IsCreated(), "native layered window");
        auto h = FindWindowW(ui::MainWindow::kClassName, nullptr);
        Check(h != nullptr, "window handle");
        RECT a{}, b{};
        GetWindowRect(h, &a);
        SendMessageW(h, WM_KEYDOWN, VK_TAB, 0);
        Sleep(550);
        SendMessageW(h, WM_TIMER, 1, 0);
        GetWindowRect(h, &b);
        std::cout << "height closed=" << a.bottom - a.top << " open=" << b.bottom - b.top << " tray=" << view.Reveal()
                  << std::endl;
        Check(b.bottom - b.top > a.bottom - a.top, "window expands");
        SendMessageW(h, WM_LBUTTONDOWN, 0, MAKELPARAM((b.right - b.left) / 2, (b.right - b.left) * 138 / 336));
        Sleep(550);
        SendMessageW(h, WM_TIMER, 1, 0);
        GetWindowRect(h, &b);
        Check(b.bottom - b.top == a.bottom - a.top, "pointer closes tray");
        SendMessageW(h, WM_CLOSE, 0, 0);
    }
    if (mode == "--quick") {
        std::erase_if(selection, [&](size_t i) {
            const auto name = tasks[i].info.label;
            return name == "DISM CHK" || name == "SFC CHK" || name == "DISK";
        });
    }
    if (mode == "--scan" || mode == "--quick") {
        runner.Start(selection);
        auto state = Wait(runner);
        if (mode=="--quick") {
            ui::Console summary(tasks,runner,net);
            ui::Canvas image(ui::layout::kCanvasWidth,ui::layout::kCanvasHeight);
            summary.Update(1);
            summary.ToggleDrawer();
            summary.Update(2);
            summary.DrawerClick({170,159});
            summary.Render(image,2);
            Capture(image,"results.ppm");
            summary.DrawerClick({210,159});
            summary.Render(image,2);
            Capture(image,"details.ppm");
        }
        for (auto i : selection)
            std::cout << tasks[i].info.label << " " << StatusName(state.statuses[i]) << " " << state.summaries[i] << std::endl;
        Check(state.finished && !state.repairsAdded, "diagnostics completed");
        Check(state.reportsReady, "reports saved");
        for (const auto &item : state.findings)
            std::cout << item << std::endl;
        std::cout << runner.LastLogPath().string() << std::endl;
    }
}
