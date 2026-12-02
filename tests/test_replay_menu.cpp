#include "replay_menu.hpp"
#include "replay_slots.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
using M=soew::ReplayMenu;
using A=soew::ReplayMenuAction;
using S=soew::ReplayMenuScreen;
using O=soew::ReplaySaveOrigin;
using E=soew::ReplayMenuEntry;
using K=soew::ReplayNameEditor;
using Slot=soew::ReplaySlotState;
unsigned checks=0;

void check(bool okay){
    ++checks;
    if(!okay)throw std::runtime_error("Replay menu check "+std::to_string(checks)+" failed");
}
struct Harness {
    M menu;
    soew::ReplayMenuCatalog catalog;
    soew::ReplayMenuCommand press(unsigned keys){menu.update(0,catalog);return menu.update(keys,catalog);}
    void key(unsigned keys){check(press(keys).action==A::None);}
    void naming_end(){
        check(menu.name_editor().selected_key()==0);
        key(M::up);key(M::left);key(M::confirm);
        check(menu.screen()==S::SaveSlots);
    }
};

void browser(){
    Harness h;auto &m=h.menu;auto &c=h.catalog;
    c.slots[1]=Slot::Unavailable;
    c.slots[99]=Slot::Ready;
    m.begin_browse();check(m.active()&&m.screen()==S::Browse&&m.page_count(c)==10&&m.selected_entry()==E{false,0});
    check(m.update(M::confirm,c).action==A::None&&m.screen()==S::Browse); // Held on modal entry.
    h.key(M::confirm);check(m.screen()==S::Browse&&m.error().empty());
    check(m.update(M::down,c).action==A::None&&m.row()==0); // Full neutral before the next key.
    h.key(M::down);h.key(M::confirm);
    check(m.screen()==S::Browse&&!m.error().empty());
    h.key(M::up|M::confirm);check(m.screen()==S::Browse&&m.page()==0&&m.row()==0&&m.error().empty());
    h.key(M::up);check(m.selected_entry()==E{false,99});
    h.key(M::left);check(m.selected_entry()==E{false,89});
    h.key(M::down);check(m.selected_entry()==E{false,90});
    h.key(M::right);check(m.selected_entry()==E{false,0});
    check(h.press(M::toggle_recording|M::confirm).action==A::ToggleRecording&&m.screen()==S::Browse);
    check(m.update(M::toggle_recording,c).action==A::None);
    check(h.press(M::toggle_recording).action==A::ToggleRecording&&m.selected_entry()==E{false,0});
    h.key(M::up);h.key(M::confirm);check(m.screen()==S::Details);
    h.key(M::toggle_recording);check(m.screen()==S::Details);
    check(m.update(M::confirm,c).action==A::None&&m.screen()==S::Details);
    h.key(M::cancel|M::confirm);check(m.screen()==S::Browse&&m.selected_entry()==E{false,99});
    h.key(M::confirm);
    const auto play=h.press(M::confirm);check(play.action==A::Play&&play.entry==E{false,99}&&play.stage==-1&&m.screen()==S::Starting);
    check(h.press(M::cancel).action==A::CancelPlay&&m.screen()==S::Details);
    m.set_playback_stages((1u<<1)|(1u<<4));
    h.key(M::right);check(m.playback_stage()==1);
    h.key(M::down);check(m.playback_stage()==4);
    h.key(M::right);check(m.playback_stage()==-1);
    h.key(M::left);check(m.playback_stage()==4);
    check(h.press(M::confirm).stage==4&&m.screen()==S::Starting);
    check(m.complete_play(false,"SEEK MISMATCH").action==A::None&&m.screen()==S::Details&&m.error()=="SEEK MISMATCH");
    check(h.press(M::confirm).action==A::Play);
    check(m.complete_play(true).action==A::Started&&!m.active());
    check(m.complete_play(true).action==A::None);
    m.begin_browse();check(h.press(M::cancel).action==A::Back&&!m.active());
}

void legacy_browser(){
    Harness h;auto &m=h.menu;auto &c=h.catalog;
    c.legacy_count=13;m.begin_browse();check(m.page_count(c)==12);
    h.key(M::up);
    check(m.page()==11&&m.row()==2&&m.selected_entry()==E{true,12});
    h.key(M::down);check(m.selected_entry()==E{false,0});
    h.key(M::left);check(m.selected_entry()==E{true,10});
    h.key(M::left);check(m.selected_entry()==E{true,0});
    h.key(M::confirm);check(m.screen()==S::Details);
    const auto play=h.press(M::confirm);check(play.action==A::Play&&play.entry==E{true,0});
    check(m.complete_play(true).action==A::Started);
    m.begin_browse();c.legacy_count=std::numeric_limits<std::size_t>::max();
    h.key(M::up);check(m.selected_entry()==E{true,c.legacy_count-1});
    c.legacy_count=0;h.key(M::down);check(m.page()<10&&m.row()<10);
}

void protected_slots(){
    Harness h;auto &m=h.menu;auto &c=h.catalog;
    c.slots[0]=Slot::ReadyProtected;c.slots[1]=Slot::UnavailableProtected;
    const std::array<std::uint8_t,2> legacy={1,0};
    c.legacy_count=legacy.size();c.legacy_ready=legacy;
    m.begin_browse();h.key(M::confirm);check(m.screen()==S::Details);
    h.key(M::cancel);h.key(M::down);h.key(M::confirm);
    check(m.screen()==S::Browse&&m.error()=="INVALID REPLAY");
    h.key(M::left);h.key(M::confirm);
    check(m.selected_entry()==E{true,1}&&m.screen()==S::Browse&&m.error()=="INVALID REPLAY");
    h.key(M::up);h.key(M::confirm);
    check(m.selected_entry()==E{true,0}&&m.screen()==S::Details);
    m.begin_save(O::Pause);h.naming_end();h.key(M::confirm);
    check(m.screen()==S::SaveSlots&&m.error()=="REPLAY SLOT PROTECTED");
    h.key(M::down);h.key(M::confirm);
    check(m.screen()==S::SaveSlots&&m.error()=="REPLAY SLOT PROTECTED");
    h.key(M::down);check(h.press(M::confirm).action==A::Write);
}

void name_grid(){
    Harness h;auto &m=h.menu;
    m.begin_save(O::Pause);check(m.screen()==S::Name&&m.origin()==O::Pause&&m.name()=="PLAYER");
    check(K::columns==17&&K::rows==3&&K::capacity==8);
    check(!K::selectable(30)&&!K::selectable(33)&&!K::selectable(44)&&!K::selectable(46)&&K::selectable(K::space_key));
    check(K::character(0)=='A'&&K::character(25)=='Z'&&K::character(43)=='9'&&K::character(29)=='?');
    h.key(M::toggle_recording);check(m.name_editor().cursor()==0&&m.screen()==S::Name);
    h.key(M::confirm);check(m.name()=="A"&&m.name_editor().cursor()==1);
    h.key(M::erase);check(m.name()=="A"&&m.name_editor().cursor()==0); // Bomb clears current, then goes back.
    h.key(M::erase);check(m.name_editor().text().empty());
    h.key(M::up);h.key(M::left);h.key(M::left);check(m.name_editor().selected_key()==K::advance_key);
    h.key(M::confirm);check(m.name_editor().cursor()==1&&m.name()=="PLAYER");
    h.key(M::left);h.key(M::left);check(m.name_editor().selected_key()==K::space_key);
    h.key(M::confirm);check(m.name_editor().text()=="  "&&m.name()=="PLAYER");
    h.key(M::right);check(m.name_editor().selected_key()==K::back_key);
    h.key(M::confirm);h.key(M::confirm);check(m.name_editor().text().empty()&&m.name_editor().cursor()==0);
    h.key(M::right);h.key(M::right);h.key(M::right);check(m.name_editor().selected_key()==34);
    for(std::size_t i=1;i<=8;++i){
        h.key(M::confirm);check(m.name_editor().text().size()==i);
    }
    check(m.name()=="00000000"&&m.name_editor().selected_key()==K::end_key);
    h.key(M::right);check(m.name_editor().selected_key()==34);
    h.key(M::confirm);check(m.name()=="00000000"); // No ninth cell even when leaving END.
    h.key(M::left);h.key(M::left);h.key(M::left);check(m.name_editor().selected_key()==K::back_key);
    h.key(M::confirm);check(m.name()=="0000000"&&m.name_editor().cells().back()==' ');
    h.key(M::right);h.key(M::right);h.key(M::confirm);check(m.screen()==S::SaveSlots);
    h.key(M::cancel);check(m.screen()==S::Name&&m.name()=="0000000");
    check(h.press(M::cancel).action==A::Back&&!m.active()&&m.origin()==O::Pause);
    m.begin_save(O::GameOver,"foo/12!?ABCDEF");
    check(m.screen()==S::Name&&m.origin()==O::GameOver&&m.name()=="FOO12!?A"&&m.name_editor().selected_key()==K::end_key);
    check(h.press(M::cancel).action==A::Back&&!m.active());
}

void save_flows(){
    Harness h;auto &m=h.menu;auto &c=h.catalog;
    c.legacy_count=13;c.slots[99]=Slot::Unavailable;
    m.begin_save(O::Clear);check(m.screen()==S::SaveChoice&&m.choice_yes());
    h.key(M::down);check(!m.choice_yes());
    check(h.press(M::confirm).action==A::Discard&&!m.active());
    m.begin_save(O::Clear);h.key(M::confirm);h.key(M::cancel);
    check(m.screen()==S::SaveChoice&&m.choice_yes());
    check(h.press(M::cancel).action==A::Back&&!m.active());
    m.begin_save(O::Clear,"reimu");h.key(M::confirm);h.naming_end();check(m.name()=="REIMU");
    check(m.page_count(c)==10);
    h.key(M::up);check(m.selected_entry()==E{false,99});
    h.key(M::confirm);check(m.screen()==S::Overwrite&&!m.choice_yes());
    h.key(M::confirm);check(m.screen()==S::SaveSlots&&m.selected_entry()==E{false,99});
    h.key(M::confirm);h.key(M::left);check(m.choice_yes());
    h.key(M::cancel|M::confirm);check(m.screen()==S::SaveSlots);
    h.key(M::confirm);check(!m.choice_yes());
    h.key(M::up);
    auto write=h.press(M::confirm);check(write.action==A::Write&&write.entry==E{false,99}&&write.replace&&m.screen()==S::Writing);
    check(m.complete_write(false).action==A::None&&m.screen()==S::SaveSlots&&!m.error().empty());
    check(m.name()=="REIMU"&&m.selected_entry()==E{false,99});
    check(m.update(M::confirm,c).action==A::None&&m.screen()==S::SaveSlots);
    h.key(M::confirm);check(!m.choice_yes()&&m.screen()==S::Overwrite);
    h.key(M::cancel);h.key(M::down);
    check(m.selected_entry()==E{false,0}&&m.error().empty());
    write=h.press(M::confirm);check(write.action==A::Write&&write.entry==E{false,0}&&!write.replace);
    const auto saved=m.complete_write(true);check(saved.action==A::Saved&&saved.entry==E{false,0}&&!m.active());
    check(m.complete_write(true).action==A::None);
    m.begin_save(O::GameOver);h.naming_end();check(m.name()=="PLAYER");
    write=h.press(M::confirm);check(write.action==A::Write&&!write.replace);
    check(m.complete_write(false).action==A::None);
    h.key(M::cancel);check(m.screen()==S::Name&&m.error().empty());
    check(h.press(M::cancel).action==A::Back&&m.origin()==O::GameOver);
}

void slowdown_files(const std::filesystem::path &base){
    using namespace soew;
    using namespace soew::native_replay_detail;
    using namespace soew::replay_slots_detail;
    unsigned n=0;
#ifdef _WIN32
    for(const auto &[len,expected]:std::array<std::pair<std::size_t,std::string_view>,5>{{
        {0,"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
        {55,"9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"},
        {56,"b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"},
        {64,"ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
        {128,"6836cf13bac400e9105071cd6af47084dfacad4e5e302c94bfed24e013afb73e"}}}){
        const auto digest=replay_digest(Bytes(len,'a'));
        check(digest&&slowdown_path({},*digest)==".soew-replay-"+std::string(expected)+".slowdown");
    }
#endif
    struct Cleanup {
        fs::path path;
        ~Cleanup(){if(!path.empty()){std::error_code ignored;fs::remove_all(path,ignored);}}
    } root;
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    for(;n<64;++n){
        auto candidate=base/("soew-slowdown-test-"+std::to_string(stamp)+"-"+std::to_string(n));
        if(fs::create_directory(candidate)){root.path=std::move(candidate);break;}
    }
    check(!root.path.empty());
    const auto write=[](const fs::path &path,const Bytes &bytes){
        std::ofstream out(path,std::ios::binary|std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
        out.close();check(static_cast<bool>(out));
    };
    const auto rep_dir=root.path/"recorded",copy_dir=root.path/"copied";
    const ReplaySlotStore store(rep_dir),copied(copy_dir);
    const ReplaySlowdownStats measured{10000,25},zero{511,0};
    NativeReplay run;
    run.events={{NativeReplayEventKind::Tick,Shot,false,false,NativeReplayContext::Gameplay}};
    run.summary.emplace();run.summary->ticks=1;run.summary->stage_scores[0]=0;
    run.summary->stage_checks[0]=NativeReplayBoundary{1,0};
    check(copied.save(0,run)==ReplaySlotSaveResult::Saved);
    check(!copied.slowdown_stats(copied.inspect(0,false)));
    check(store.save(0,run,nullptr,measured)==ReplaySlotSaveResult::Saved);
    const auto rep=read_file(store.path(0));
    auto measured_run=run;measured_run.slowdown=measured;
    check(get(rep,8,2)==slowdown_version&&rep.size()==encode(run).size()+16&&store.load(0)==measured_run);
    check(store.inspect(0,false).listing->slowdown==measured);
    check(std::distance(fs::directory_iterator(rep_dir),fs::directory_iterator{})==1);
    fs::copy_file(store.path(0),copied.path(1));
    check(copied.load(1)==measured_run&&copied.slowdown_stats(copied.inspect(1,false))==measured);
    fs::rename(copied.path(1),copy_dir/"renamed.rep");
    const auto loose=copied.legacy_entries();
    check(loose.size()==1&&copied.slowdown_stats(loose.front())==measured);

    const auto confirmed=store.inspect(0);
    check(store.save(0,run,nullptr,zero)==ReplaySlotSaveResult::NeedsConfirmation);
    check(store.save(0,run,confirmed,zero)==ReplaySlotSaveResult::Saved);
    check(store.load(0).slowdown==zero&&store.slowdown_stats(store.inspect(0,false))==zero);
    check(!store.slowdown_stats(confirmed)&&store.save(0,run,confirmed,measured)==ReplaySlotSaveResult::Changed);
    check(store.save(3,run,nullptr,measured)==ReplaySlotSaveResult::Saved);
    for(const auto &item:fs::directory_iterator(rep_dir))check(item.path().extension()==".rep");
#ifdef _WIN32
    // Independent fixture matching the old sidecar layout.
    const auto old_rep=read_file(copied.path(0));
    const auto digest=replay_digest(old_rep);
    check(digest.has_value());
    const auto meta=slowdown_path(copy_dir,*digest);
    Bytes legacy_stats{'S','O','E','W','S','L','O','W'};
    put(legacy_stats,1,2);put(legacy_stats,0,2);
    legacy_stats.insert(legacy_stats.end(),digest->begin(),digest->end());
    put(legacy_stats,measured.active_ms,8);put(legacy_stats,measured.lost_ms,8);
    put(legacy_stats,slowdown_crc(legacy_stats),4);
    write(meta,legacy_stats);
    check(copied.load(0)==run&&copied.slowdown_stats(copied.inspect(0,false))==measured);
    auto changed=run;changed.events[0].input=Bomb;
    const auto changed_rep=encode(changed);
    check(listing(changed_rep)==listing(old_rep));
    write(copied.path(0),changed_rep);
    const auto wrong_digest=replay_digest(changed_rep);
    check(wrong_digest&&wrong_digest!=digest);
    write(slowdown_path(copy_dir,*wrong_digest),legacy_stats);
    check(!copied.slowdown_stats(copied.inspect(0,false)));
    write(copied.path(0),old_rep);
    legacy_stats[52]^=1;write(meta,legacy_stats);
    check(copied.load(0)==run&&!copied.slowdown_stats(copied.inspect(0,false)));
#endif
    auto invalid_stats=run;invalid_stats.name="INVALID";
    check(store.save(6,invalid_stats,nullptr,ReplaySlowdownStats{10,11})==ReplaySlotSaveResult::Saved);
    check(store.load(6)==invalid_stats&&!store.slowdown_stats(store.inspect(6,false)));
    auto invalid_rep=rep;invalid_rep[0]^=1;
    const auto good_entry=store.inspect(3,false);
    write(store.path(3),invalid_rep);
    check(store.inspect(3,false).status==ReplaySlotStatus::Corrupt&&!store.slowdown_stats(good_entry));

    auto legacy=run;legacy.summary.reset();legacy.events[0].context=NativeReplayContext::Legacy;
    write(store.path(7),encode(legacy,version));
    write(store.path(8),encode(run,v2_version));
    check(store.load(7)==legacy&&!store.slowdown_stats(store.inspect(7,false)));
    check(store.load(8)==run&&!store.slowdown_stats(store.inspect(8,false)));

    PracticeSpec spec;spec.stage=1;spec.section=PracticeSection::Chapter;spec.chapter_id=50;
    for(auto [slot,rule]:{std::pair{4u,PracticeStartRule::LegacyV4},std::pair{5u,PracticeStartRule::Calibrated}}){
        auto practice=run;practice.config=practice_replay_config(spec,2,false,false);
        practice.practice=NativeReplayPractice{spec,Language::English,1,rule};
        practice.summary->final_stage=1;
        std::swap(practice.summary->stage_scores[0],practice.summary->stage_scores[1]);
        std::swap(practice.summary->stage_checks[0],practice.summary->stage_checks[1]);
        check(store.save(slot,practice,nullptr,measured)==ReplaySlotSaveResult::Saved);
        check(copied.save(slot,practice)==ReplaySlotSaveResult::Saved);
        const auto bytes=read_file(store.path(slot));
        const auto old_bytes=read_file(copied.path(slot));
        check(get(old_bytes,8,2)==slot&&copied.load(slot)==practice);
        practice.slowdown=measured;
        check(get(bytes,8,2)==slowdown_version&&bytes.size()==old_bytes.size()+16&&store.load(slot)==practice);
        check(store.slowdown_stats(store.inspect(slot,false))==measured&&!copied.slowdown_stats(copied.inspect(slot,false)));
    }
}
}

int main(int argc,char **argv){
    try{
        browser();legacy_browser();protected_slots();name_grid();save_flows();
        slowdown_files(argc>1?std::filesystem::path(argv[1]):std::filesystem::current_path());
    }
    catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"Replay menu: "<<checks<<" checks\n";
}
