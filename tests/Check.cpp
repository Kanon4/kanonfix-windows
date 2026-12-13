#include "core/TaskCatalog.h"
#include "core/TaskRunner.h"
#include "core/Connectivity.h"
#include "platform/Com.h"
#include "platform/EventLog.h"
#include "platform/FileCleaner.h"
#include "ui/Console.h"
#include "ui/Layout.h"
#include <iostream>
#include <set>
#include <fstream>
#include <stdexcept>
using namespace kf;
void Check(bool pass, const char* name)
{
    std::cout << (pass ? "PASS " : "FAIL ") << name << std::endl;
    if (!pass) throw std::runtime_error(name);
}
RunSnapshot Wait(TaskRunner& runner)
{
    auto last = size_t(-1);
    while (true) {
        auto s = runner.Snapshot();
        if (s.position != last) {
            std::cout << "step " << s.position << "/" << s.total << std::endl;
            last = s.position;
        }
        if (!s.running) return s;
        Sleep(100);
    }
}

int main(int argc, char** argv)
{
    const ComApartment com(COINIT_APARTMENTTHREADED);
    Connectivity net;
    TaskDefinition fake[] = {
        {{.label="SFC CHK", .repairs={"DISM FIX","SFC FIX"}}, [](TaskContext&){return TaskOutcome::Warning("TEST").WithRepair();}},
        {{.label="RESTORE", .page=TaskPage::Fix}, [](TaskContext&){return TaskOutcome::Failed("PROTECTION OFF");}},
        {{.label="DISM FIX", .page=TaskPage::Fix}, [](TaskContext&){return TaskOutcome::Ok("MOCK");}},
        {{.label="SFC FIX", .page=TaskPage::Fix}, [](TaskContext&){return TaskOutcome::Ok("MOCK");}},
        {{.label="SMART"}, [](TaskContext&){return TaskOutcome::Failed("BACKUP NOW");}}
    };
    TaskRunner mock(fake, net);
    Check(!mock.Start({}) && !mock.Start({99}), "invalid selection");
    Check(!mock.AutoRepair() && mock.Start({0,0}), "safe default");
    auto r = Wait(mock);
    Check(r.total==1 && r.repairsAdded==0,"deduplication and scan only");
    mock.SetAutoRepair(true);
    mock.Start({0});
    r = Wait(mock);
    Check(r.statuses[1]==TaskStatus::Failed && r.skipped==2,"failed restore blocks both repairs");
    mock.Start({0,2,4});
    r = Wait(mock);
    Check(r.skipped==2 && r.failures==1,"critical disk preflight");
    auto tasks = TaskCatalog();
    std::set<std::string_view> labels;
    std::vector<size_t> selection;
    for (size_t i=0;i<tasks.size();++i) {
        const auto& info = tasks[i].info;
        if (!labels.insert(info.label).second || !tasks[i].run || info.helpArabic.empty() || info.helpEnglish.empty()) return 2;
        if (info.routine && info.page != TaskPage::Scan) return 3;
        for (auto repair : info.repairs) if (!repair.empty() && repair!="DISM FIX" && repair!="SFC FIX") return 4;
        if (info.page==TaskPage::Scan || info.page==TaskPage::Diagnose) selection.push_back(i);
    }
    std::cout << "catalog " << tasks.size() << std::endl;
    TaskRunner runner(tasks,net);
    if (argc!=2) return 0;
    std::string mode = argv[1];
    bool threw=false;
    try { (void)QueryEvents(L"Nonexistent-KanonFix-Channel",L"*",1); } catch(...) {threw=true;}
    Check(threw,"missing log is not healthy");
    if (mode=="--quick") {
        std::erase_if(selection, [&](size_t i) {
            const auto name=tasks[i].info.label;
            return name=="DISM CHK" || name=="SFC CHK" || name=="DISK";
        });
        for(size_t i=0;i<tasks.size();++i) if(tasks[i].info.label=="USB TEST") selection.push_back(i);
    }
    if (mode=="--scan" || mode=="--quick") {
        runner.Start(selection);
        auto state=Wait(runner);
        for (auto i : selection)
            std::cout << tasks[i].info.label << " " << StatusName(state.statuses[i]) << " " << state.summaries[i] << std::endl;
        Check(state.finished && !state.repairsAdded,"diagnostics completed");
        Check(state.reportsReady,"reports saved");
        for (const auto& item : state.findings) std::cout << item << std::endl;
        std::cout << runner.LastLogPath().string() << std::endl;
    }
}
