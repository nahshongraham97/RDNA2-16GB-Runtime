// CPU-only optimizer preparation: no contexts, model files, inference or GPU.
#include "speculative.h"
#include "llama-storage-workspace.h"
#include <cstdio>
#include <stdexcept>

static unsigned checks=0;
#define CHECK(x) do {++checks;if(!(x)){std::fprintf(stderr,"line %d, check %u: %s\n",__LINE__,checks,#x);throw std::runtime_error("speculative storage workspace check failed");}} while(0)
static llama_tokens draft(common_speculative *spec,const llama_tokens &prefix) {
    llama_tokens result;
    auto &params=common_speculative_get_draft_params(spec,0);
    // id_last is the newly sampled token AFTER the evaluated prefix. Repeating
    // prefix.back() would ask for a nonexistent doubled-token ngram and make
    // this periodic fixture return an empty draft.
    params.drafting=true;params.prompt=&prefix;params.result=&result;params.id_last=10+llama_token(prefix.size()%7);
    common_speculative_draft(spec);return result;
}
int main() {
    try {
        common_params_speculative params;
        params.types={COMMON_SPECULATIVE_TYPE_NGRAM_MOD};
        params.ngram_mod.n_match=24;params.ngram_mod.n_max=8;params.ngram_mod.n_min=1;
        common_speculative_ptr source(common_speculative_init(params,1));CHECK(bool(source));
        common_speculative_state_workspace info;
        CHECK(common_speculative_state_workspace_query(source.get(),0,info));
        CHECK(info.serialized_bytes==0 && info.export_output_bytes==0 && info.export_scratch_bytes==0);
        CHECK(info.ngram_rebuild_bytes>16ull*1024*1024 && info.ngram_rebuild_bytes<17ull*1024*1024);
        common_speculative_state_workspace invalid;
        CHECK(!common_speculative_state_workspace_query(source.get(),1,invalid));
        auto &pool=llama_storage::shared_workspace();const auto baseline=pool.snapshot().reserved_bytes;
        {
            auto ticket=pool.try_acquire(info.ngram_rebuild_bytes);CHECK(bool(ticket));
            common_speculative_ptr rebuilt(common_speculative_ngram_rebuild_init(source.get()));CHECK(bool(rebuilt));
            CHECK(common_speculative_n_max(source.get())==common_speculative_n_max(rebuilt.get()));
            common_speculative_state_workspace copied;
            CHECK(common_speculative_state_workspace_query(rebuilt.get(),0,copied));
            CHECK(copied.ngram_rebuild_bytes==info.ngram_rebuild_bytes);
            llama_tokens prefix;prefix.reserve(512);for(int i=0;i<512;++i)prefix.push_back(10+i%7);
            common_speculative_begin(source.get(),0,prefix);common_speculative_begin(rebuilt.get(),0,prefix);
            const auto expected=draft(source.get(),prefix);
            CHECK(!expected.empty() && expected.size()<=size_t(params.ngram_mod.n_max));
            CHECK(expected==draft(rebuilt.get(),prefix));
            // Query and prepare a zero-state reset without allocating an input
            // vector; corrupt nonempty ngRAM envelopes are rejected by query.
            size_t bytes=0;CHECK(common_speculative_state_prepare_workspace_query(source.get(),0,nullptr,0,bytes));
            auto plan_ticket=pool.try_acquire(bytes);CHECK(bool(plan_ticket));
            using plan_ptr=std::unique_ptr<common_speculative_state_restore_plan,decltype(&common_speculative_state_restore_plan_free)>;
            plan_ptr plan(common_speculative_prepare_state(source.get(),0,nullptr,0),common_speculative_state_restore_plan_free);
            CHECK(bool(plan));common_speculative_state_restore_plan_commit(plan.get());
            const uint8_t bad=1;CHECK(!common_speculative_state_prepare_workspace_query(source.get(),0,&bad,1,bytes));
            CHECK(bytes==0);
        }
        CHECK(pool.snapshot().reserved_bytes==baseline);
        params.types={COMMON_SPECULATIVE_TYPE_NGRAM_SIMPLE,COMMON_SPECULATIVE_TYPE_NGRAM_MOD};
        common_speculative_ptr mixed(common_speculative_init(params,1));CHECK(bool(mixed));
        CHECK(!common_speculative_state_workspace_query(mixed.get(),0,invalid));
        CHECK(common_speculative_ngram_rebuild_init(mixed.get())==nullptr);
        std::printf("speculative storage workspace: %u checks PASS\n",checks);return 0;
    }catch(const std::exception &error){std::fprintf(stderr,"%s\n",error.what());return 1;}
}
