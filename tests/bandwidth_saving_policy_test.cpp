#include <windows.h>
#include <cstdio>
#include <initializer_list>
#include <vector>
#include <cstring>
#include "bandwidth_saving_policy.h"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr,"Line %d: %s\n",__LINE__,#c); return 1; } } while (false)

int main() {
    using namespace bandwidth_saving_policy;
    constexpr SpatialSettings original{};
    CHECK(original.Original());
    CHECK(Normalize({-1,99,7,9,101}).Original());
    CHECK(Active(true,true));
    CHECK(!Active(true,false));
    CHECK(!Active(false,true));
    CHECK(!Active(false,false));

    const int distances[]{0,9,10,500,990,999,1000,1001,5000};
    const int angles[]{2,3,4,5,8};
    const int strengths[]{0,25,50,75,100};
    for (int d : distances) {
        CHECK(DistanceX4(d,100) == NativeDistanceWeight(d)*4);
        CHECK(DistanceX4(d,0) == 400);
        for (int a : angles) {
            CHECK(AngleX4(a,100)==a*4);
            CHECK(AngleX4(a,0)==4);
            for (bool visible : {false,true}) for (bool enemy : {false,true}) {
                CHECK(PlayerScore(original,d,a,visible,enemy,0,0,51)
                      == NativePlayerScore(d,a,visible,enemy));
                for (int s : strengths) {
                    const SpatialSettings setting{s,s,4,4,s};
                    const int score=PlayerScore(setting,d,a,visible,enemy,0,0,51);
                    CHECK(score>=0 && score<0x07FFFFFF);
                }
            }
        }
    }
    CHECK(NativeDistanceWeight(999)==1);
    CHECK(NativeDistanceWeight(1000)==0);
    CHECK(DistanceX4(1001,75)==100);
    CHECK(DistanceX4(1001,50)==200);
    CHECK(DistanceX4(1001,25)==300);
    CHECK(AngleX4(8,75)==25);
    CHECK(AngleX4(8,50)==18);
    CHECK(AngleX4(8,25)==11);

    SpatialSettings s{};
    s.distance=0;
    CHECK(PlayerScore(s,0,8,true,true,0,0,51)==PlayerScore(s,5000,8,true,true,0,0,51));
    s={}; s.angle=0;
    CHECK(PlayerScore(s,50,2,true,true,0,0,51)==PlayerScore(s,50,8,true,true,0,0,51));
    s={}; s.occlusionX4=4;
    CHECK(PlayerScore(s,50,8,true,true,0,0,51)==PlayerScore(s,50,8,false,true,0,0,51));
    s={}; s.teamX4=4;
    CHECK(PlayerScore(s,50,8,true,true,0,0,51)==PlayerScore(s,50,8,true,false,0,0,51));
    s={0,0,4,4,0};
    CHECK(PlayerScore(s,5000,2,false,false,0,0,51)==PlayerScore(s,0,8,true,true,0,0,51));
    for (int cursor=0;cursor<51;++cursor)
        for (int candidate=0;candidate<51;++candidate) {
            if (cursor!=candidate)
                CHECK(PlayerScore(s,0,8,true,true,cursor,cursor,51)>
                      PlayerScore(s,0,8,true,true,candidate,cursor,51));
        }
    for (int native=-1;native<=1024;++native) {
        CHECK(TrajectoryScore(native,100)==native);
        CHECK(TrajectoryScore(native,0)==(native<0?native:1024));
        for (int strength: strengths) {
            const int score=TrajectoryScore(native,strength);
            CHECK(native<0 ? score==native : score>=native && score<=1024);
        }
    }
    CHECK(TrajectoryScore(0,75)==256);
    CHECK(TrajectoryScore(0,50)==512);
    CHECK(TrajectoryScore(0,25)==768);

    CHECK(BudgetSettings{}.Original());
    CHECK(NormalizeBudgets({51,64,128}).Original());
    CHECK(!NormalizeBudgets({50,32,64}).Original());
    CHECK(PlayerBudget(15)==15 && WorldBudget(24)==24 && TrajectoryBudget(48)==48);
    CHECK(NativeBudget(BudgetPath::Player)==10 && NativeBudget(BudgetPath::World)==8
          && NativeBudget(BudgetPath::Trajectory)==12);
    CHECK(ReservedBytes(BudgetPath::Player)==6680);
    CHECK(ReservedBytes(BudgetPath::Trajectory)==6224);
    CHECK(ReservedBytes(BudgetPath::World)==1024);
    for (auto phase: {BudgetPath::Player,BudgetPath::Trajectory,BudgetPath::World}) {
        const int room=kPacketMessageBytes-ReservedBytes(phase)-40-kPackingAllowance;
        CHECK(ExtraFits(phase,{1024,room,true},40));
        CHECK(!ExtraFits(phase,{1024,room+1,true},40));
        CHECK(!ExtraFits(phase,{ReservedNodes(phase),0,true},40));
        CHECK(ExtraFits(phase,{ReservedNodes(phase)+1,0,true},40));
        CHECK(!ExtraFits(phase,{1024,0,false},40));
        CHECK(!ExtraFits(phase,{1024,0,true},641));
        CHECK(!ExtraFits(phase,{1024,0,true},0));
        CHECK(!ExtraFits(phase,{1024,-1,true},40));
    }
    // Synthetic native queue: two unsent records and one already assigned
    // to a packet. The latter occupies a node but not current packing bytes.
    std::vector<std::uint8_t> storage(0x2C+0x29C*1024);
    auto* q=storage.data();
    auto write32=[](std::uint8_t* address,std::uint32_t value){std::memcpy(address,&value,4);};
    auto ptr=[](const void* address){return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(address));};
    auto node=[&](int i){return q+0x2C+0x29C*i;};
    write32(q+8,1024); write32(q,ptr(node(3))); write32(node(3),ptr(q));
    auto load=InspectBudgetQueue(q);
    CHECK(load.valid && load.freeNodes==1024 && load.unsentBytes==0);
    write32(q+8,1021); write32(q+0x14,3);
    write32(q+0x0C,ptr(node(0))); write32(q+0x10,ptr(node(2)));
    for(int i=0;i<3;++i) {
        auto* n=node(i);
        write32(n,ptr(q)); write32(n+4,i?ptr(node(i-1)):0);
        write32(n+8,i<2?ptr(node(i+1)):0);
        std::uint16_t bytes=static_cast<std::uint16_t>(40+i);
        std::memcpy(n+0x14,&bytes,2); n[0x17]=1;
    }
    write32(node(1)+0x0C,77);
    load=InspectBudgetQueue(q);
    CHECK(load.valid && load.freeNodes==1021 && load.unsentBytes==102);
    write32(node(2)+8,ptr(node(0))); CHECK(!InspectBudgetQueue(q).valid);
    write32(node(2)+8,0); CHECK(InspectBudgetQueue(q).valid);
    write32(q+0x0C,ptr(node(0))+1); CHECK(!InspectBudgetQueue(q).valid);
    write32(q+0x0C,ptr(node(0))); q[0x18]=1; CHECK(!InspectBudgetQueue(q).valid);
    q[0x18]=0; write32(q,0); CHECK(!InspectBudgetQueue(q).valid);
    write32(q,ptr(node(3))); CHECK(InspectBudgetQueue(q).valid);
    q[0x18]=0; write32(q+8,1024); CHECK(!InspectBudgetQueue(q).valid);
    write32(q+8,1021); std::uint16_t bad=641; std::memcpy(node(0)+0x14,&bad,2);
    CHECK(!InspectBudgetQueue(q).valid);

    CHECK(ClientPriorityBudget(-1)==2 && ClientPriorityBudget(5)==2);
    for (int cap=0;cap<=4;++cap) CHECK(ClientPriorityBudget(cap)==cap);
    std::array<PriorityCandidate,kMaxPriorityPlayers> candidates{};
    for (int i=0;i<10;++i) candidates[i]={i,true};
    candidates[0].eligible=false; // recipient
    candidates[4].eligible=false;
    const std::uint8_t hints[]{1,1,0,4,255,2,2,3,5,6,7,8,9};
    for (int cap=0;cap<=4;++cap) {
        auto plan=PlanClientPriority(candidates,10,0,hints,sizeof(hints),cap,10);
        CHECK(plan.rotating==1 && plan.cursor==1);
        CHECK(plan.requested==cap && plan.forced[1]);
        CHECK(!plan.forced[0] && !plan.forced[4]);
        int forced=0; for(bool value:plan.forced) if(value) ++forced;
        CHECK(forced==cap+1);
        CHECK(plan.forced[2]==(cap>=1));
        CHECK(plan.forced[3]==(cap>=2));
        CHECK(plan.forced[5]==(cap>=3));
        CHECK(plan.forced[6]==(cap>=4));
    }
    auto plan=PlanClientPriority(candidates,10,3,hints,sizeof(hints),4,10);
    CHECK(plan.rotating==5 && plan.cursor==5 && plan.requested==4);
    plan=PlanClientPriority(candidates,10,9,hints,sizeof(hints),0,10);
    CHECK(plan.rotating==1 && plan.cursor==1 && plan.requested==0);
    // Rotate across all eligible records even when the same hints recur.
    std::array<bool,kMaxPriorityPlayers> visited{};
    int cursor=0;
    for(int i=0;i<10;++i) {
        plan=PlanClientPriority(candidates,10,cursor,hints,sizeof(hints),4,10);
        CHECK(plan.rotating>=0); visited[plan.rotating]=true; cursor=plan.cursor;
    }
    for(int i=0;i<10;++i) CHECK(visited[i]==candidates[i].eligible);
    plan=PlanClientPriority(candidates,10,0,hints,sizeof(hints),4,3);
    CHECK(plan.rotating==1 && plan.requested==1); // reserve ordinary slot
    plan=PlanClientPriority(candidates,10,0,nullptr,0,4,50);
    CHECK(plan.rotating==1 && plan.requested==0);
    plan=PlanClientPriority(candidates,10,99,hints,sizeof(hints),4,50);
    CHECK(plan.rotating==1 && plan.requested==4);
    plan=PlanClientPriority(candidates,52,0,hints,sizeof(hints),4,50);
    CHECK(plan.rotating==-1 && plan.requested==0);
    std::array<PriorityCandidate,kMaxPriorityPlayers> empty{};
    plan=PlanClientPriority(empty,51,0,hints,sizeof(hints),4,50);
    CHECK(plan.rotating==-1 && plan.requested==0);
    std::array<std::uint8_t,52> longHints{};
    longHints.fill(255); longHints[51]=2;
    plan=PlanClientPriority(candidates,10,0,longHints.data(),52,4,50);
    CHECK(plan.rotating==1 && plan.requested==0); // retain native 51-ID cap
    SpatialSettings hintOnly{}; hintOnly.clientPriorityBudget=0;
    CHECK(hintOnly.PlayerOriginal() && hintOnly.budgets.Original() && !hintOnly.Original());
    hintOnly.clientPriorityBudget=7; CHECK(Normalize(hintOnly).Original());

    wchar_t dir[MAX_PATH]{},path[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,dir)>0);
    CHECK(GetTempFileNameW(dir,L"bsp",0,path)!=0);
    struct Cleanup { const wchar_t* p; ~Cleanup(){DeleteFileW(p);} } cleanup{path};
    CHECK(Read(path).Original());
    CHECK(WritePrivateProfileStringW(L"BandwidthSavingPolicy",L"DistancePriorityStrength",L"25",path));
    CHECK(WritePrivateProfileStringW(L"BandwidthSavingPolicy",L"AnglePriorityStrength",L"invalid",path));
    CHECK(WritePrivateProfileStringW(L"BandwidthSavingPolicy",L"OcclusionPriorityMultiplierX4",L"10",path));
    CHECK(WritePrivateProfileStringW(L"BandwidthSavingPolicy",L"TeamPriorityMultiplierX4",L"5",path));
    CHECK(WritePrivateProfileStringW(L"BandwidthSavingPolicy",L"TrajectoryPriorityStrength",L"0",path));
    CHECK(WritePrivateProfileStringW(L"BandwidthSavingPolicy",L"PlayerUpdateBudget",L"50",path));
    CHECK(WritePrivateProfileStringW(L"BandwidthSavingPolicy",L"WorldEntityUpdateBudget",L"64",path));
    CHECK(WritePrivateProfileStringW(L"BandwidthSavingPolicy",L"TrajectoryEventUpdateBudget",L"48",path));
    CHECK(Read(path).clientPriorityBudget==2);
    CHECK(WritePrivateProfileStringW(L"BandwidthSavingPolicy",L"ClientRequestedPriorityBudget",L"0",path));
    CHECK(Read(path).clientPriorityBudget==0);
    CHECK(WritePrivateProfileStringW(L"BandwidthSavingPolicy",L"ClientRequestedPriorityBudget",L"5",path));
    CHECK(Read(path).clientPriorityBudget==2);
    CHECK(WritePrivateProfileStringW(L"BandwidthSavingPolicy",L"ClientRequestedPriorityBudget",L"4",path));
    s=Read(path);
    CHECK(s.clientPriorityBudget==4);
    CHECK(s.budgets.player==50 && s.budgets.world==8 && s.budgets.trajectory==48);
    CHECK(s.distance==25 && s.angle==100 && s.occlusionX4==10 && s.teamX4==5 && s.trajectory==0);
    CHECK(Install(original));
    // This test executable is not the supported game. Non-default settings
    // must fail closed without writing the host image.
    CHECK(!Install(s));
    return 0;
}
