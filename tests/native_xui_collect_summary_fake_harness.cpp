#include "fixes/custom_map_asset_isolation/NativeXuiInstanceOwner.h"
#include <cstdio>
#include <cstdlib>
#include <chrono>
namespace x = dluma::fixes::custom_map_asset_isolation::xui_instance;
namespace content = dluma::fixes::custom_map_asset_isolation::xui_content;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %d: %s\n", __LINE__, #x); return false; } } while (0)
struct Fixture {
    x::State* state = new x::State;
    Fixture() { if (!x::SealStartup(state)) std::abort(); }
    ~Fixture() { delete state; }
    bool Create(content::Key manager, std::uintptr_t object, x::Life life) {
        x::Writer writer = {};
        x::Instance value = {};
        value.manager = manager;
        value.object = object;
        value.interface_object = object + 16;
        value.vtable = 0x3000;
        value.life = life;
        return x::BeginWriter(state, &writer) && x::Created(state, value) &&
            x::EndWriter(state, &writer);
    }
    bool Collect(content::Key manager, std::uint32_t expected, bool nested = false) {
        x::Writer writer = {};
        if (!x::BeginWriter(state, &writer)) return false;
        const bool ok = nested ? x::CollectedNested(state, manager, expected, true, writer) :
            x::Collected(state, manager, expected, true, writer.revision);
        return x::EndWriter(state, &writer) && ok;
    }
};
bool CheckSummary(const x::State* state) {
    if (state->retired_counts_incomplete) return false;
    for (const auto& owner : state->retired_owners) {
        if (!owner.count) continue;
        std::uint32_t actual = 0;
        for (const auto& record : state->records)
            if (record.life == x::Life::Retired &&
                record.manager.manager == owner.manager.manager &&
                record.manager.generation == owner.manager.generation)
                ++actual;
        if (actual != owner.count) return false;
    }
    for (const auto& record : state->records) {
        if (record.life != x::Life::Retired) continue;
        bool found = false;
        for (const auto& owner : state->retired_owners)
            if (owner.count && owner.manager.manager == record.manager.manager &&
                owner.manager.generation == record.manager.generation) found = true;
        if (!found) return false;
    }
    return true;
}
bool EmptyOtherOwnerAndReuse() {
    Fixture f;const content::Key a = {0x1000,1}, b = {0x2000,1};
    CHECK(f.Create(b,0x5000,x::Life::Retired));
    const auto rev = f.state->revision;
    CHECK(f.Collect(a,0));
    CHECK(f.state->revision == rev + 3);
    CHECK(f.state->records[0].life == x::Life::Retired);
    CHECK(CheckSummary(f.state));
    CHECK(f.Collect(b,1,true));
    CHECK(f.state->records[0].life == x::Life::Destroyed);
    CHECK(CheckSummary(f.state));
    CHECK(f.Create(b,0x5000,x::Life::Active));
    x::Writer w = {};
    CHECK(x::BeginWriter(f.state,&w));
    CHECK(x::Retired(f.state,b,0x5000));
    CHECK(x::Retired(f.state,b,0x5000));
    CHECK(x::EndWriter(f.state,&w));
    CHECK(CheckSummary(f.state));
    CHECK(f.Collect(b,1));CHECK(CheckSummary(f.state));
    return true;
}
bool BulkAndManagerDestruction() {
    Fixture f;const content::Key a={0x1000,1}, b={0x1000,2};
    CHECK(f.Create(a,0x5000,x::Life::Active));
    CHECK(f.Create(a,0x5100,x::Life::Active));
    CHECK(f.Create(b,0x5200,x::Life::Retired));
    x::Writer w={};CHECK(x::BeginWriter(f.state,&w));
    CHECK(x::AllRetired(f.state,a));
    CHECK(x::EndWriter(f.state,&w));
    CHECK(CheckSummary(f.state));CHECK(f.Collect(a,2,true));
    CHECK(x::ManagerDestroyed(f.state,b));CHECK(CheckSummary(f.state));
    CHECK(f.Collect(b,0));
    return true;
}
bool RejectionsStillFenceAndCount() {
    {
        Fixture f;const content::Key a={0x1000,1};
        CHECK(f.Create(a,0x5000,x::Life::Retired));
        x::Writer w={};CHECK(x::BeginWriter(f.state,&w));
        CHECK(!x::Collected(f.state,a,0,true,w.revision));
        CHECK(f.state->first_loss.reason==x::Loss::CollectorCount);
        CHECK(f.state->first_loss.expected==0&&f.state->first_loss.actual==1);
        CHECK(f.state->records[0].life==x::Life::Retired);
    }
    {
        Fixture f;const content::Key a={0x1000,1};
        x::Writer w={};CHECK(x::BeginWriter(f.state,&w));
        CHECK(!x::Collected(f.state,a,0,false,w.revision));
        CHECK(f.state->first_loss.reason==x::Loss::CollectorFence);
    }
    return true;
}
bool OverflowFallsBackToAuthoritativeRecords() {
    Fixture f;
    for(std::uintptr_t n=0;n<x::kRetiredOwners+1;n++)
        CHECK(f.Create({0x10000+n*256,1},0x100000+n*256,x::Life::Retired));
    CHECK(f.state->retired_counts_incomplete);
    CHECK(f.Collect({0x900000,1},0));
    CHECK(f.Collect({0x10000+x::kRetiredOwners*256,1},1,true));
    CHECK(f.state->retired_counts_incomplete&&!f.state->lost);
    return true;
}
bool Benchmark() {
    Fixture f;const content::Key a={0x1000,1},b={0x2000,1};
    CHECK(f.Create(b,0x5000,x::Life::Retired));
    constexpr unsigned iterations=3000;
    const auto start=std::chrono::steady_clock::now();
    for(unsigned i=0;i<iterations;i++)CHECK(f.Collect(a,0,(i&1)!=0));
    const double ms=std::chrono::duration<double,std::milli>(
        std::chrono::steady_clock::now()-start).count();
    std::printf("Empty collection with another owner's retired entry: %.3f ms for %u calls\n",ms,iterations);
    CHECK(CheckSummary(f.state));CHECK(f.Collect(b,1));
    return true;
}
int main() {
    if(!EmptyOtherOwnerAndReuse()||!BulkAndManagerDestruction()||
       !RejectionsStillFenceAndCount()||!OverflowFallsBackToAuthoritativeRecords()||!Benchmark()) return 1;
    std::puts("PASS XUI retired-count summary and fallback");return 0;
}
