// Actual framed CPU storage + CPU tensor adapters, no model/GPU inference.
#include "llama-io-storage.h"
#include "ggml-cpu.h"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs=std::filesystem;
using namespace llama_storage;
static unsigned checks=0;
#define CHECK(x) do {++checks;if(!(x))throw std::runtime_error(std::to_string(__LINE__)+": " #x);}while(false)
template<class F> static void rejects(F f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}CHECK(rejected);}
static unsigned char pattern(size_t at){return static_cast<unsigned char>((at*37+at/257)%251);}
static bool aborted(void *arg){return static_cast<std::atomic<bool>*>(arg)->load();}
struct cpu_tensor {
    ggml_context *ctx=nullptr;ggml_backend_buffer_t buffer=nullptr;ggml_tensor *tensor=nullptr;
    explicit cpu_tensor(size_t bytes){
        ggml_init_params p={ggml_tensor_overhead()+1024,nullptr,true};ctx=ggml_init(p);CHECK(ctx);
        tensor=ggml_new_tensor_1d(ctx,GGML_TYPE_I8,int64_t(bytes));CHECK(tensor);
        buffer=ggml_backend_alloc_ctx_tensors_from_buft(ctx,ggml_backend_cpu_buffer_type());CHECK(buffer);
    }
    ~cpu_tensor(){if(buffer)ggml_backend_buffer_free(buffer);if(ctx)ggml_free(ctx);}
};
static stream_options options(const fs::path &root,uint64_t bytes){stream_options o;o.cache_root=root.u8string();o.logical_bytes=bytes;o.maximum_logical_bytes=bytes;return o;}
int main(int argc,char **argv){try{
    CHECK(argc==2);const auto root=fs::absolute(fs::u8path(argv[1]));CHECK(root.root_name()==L"D:");CHECK(!fs::exists(root));fs::create_directories(root);
    const auto baseline=shared_workspace().snapshot().reserved_bytes;
    constexpr size_t scalar=65536+37,large=65536+19,tensor_bytes=257,trailer=13;
    const size_t total=scalar+large+tensor_bytes+trailer;
    std::vector<unsigned char> expected(total);for(size_t i=0;i<total;++i)expected[i]=pattern(i);
    const auto path=root/"mixed.bin";auto o=options(root,total);stream_result result;
    {
        auto writer=stream_writer::create((root/"mixed.new").u8string(),o);
        const auto before=shared_workspace().snapshot().reserved_bytes;
        {
            llama_io_write_storage sink(*writer);CHECK(shared_workspace().snapshot().reserved_bytes>=before+65536);
            for(size_t i=0;i<scalar;++i)sink.write(expected.data()+i,1);
            CHECK(sink.n_bytes()==scalar);sink.write(expected.data()+scalar,large);
            cpu_tensor tensor(tensor_bytes);ggml_backend_tensor_set(tensor.tensor,expected.data()+scalar+large,0,tensor_bytes);
            sink.write_tensor(tensor.tensor,0,tensor_bytes);sink.write(expected.data()+total-trailer,trailer);
            CHECK(sink.n_bytes()==total);sink.finish_metadata();sink.finish_metadata();CHECK(sink.n_bytes()==total);
            rejects([&]{sink.write(expected.data(),1);});
        }
        CHECK(shared_workspace().snapshot().reserved_bytes==before);
        result=writer->finish();writer->publish_as(path.u8string());
    }
    {
        std::shared_ptr<stream_reader> reader=stream_reader::open(path.u8string(),result,o);
        llama_io_read_storage source(reader,path.u8string(),true);
        const auto before=reader->metrics().read_at_calls;
        for(size_t i=0;i<scalar;++i){unsigned char byte=0;source.read(&byte,1);CHECK(byte==expected[i]);}
        CHECK(source.n_bytes()==scalar);CHECK(reader->metrics().read_at_calls-before==2);
        std::vector<unsigned char> direct(large);source.read(direct.data(),direct.size());
        CHECK(std::equal(direct.begin(),direct.end(),expected.begin()+scalar));
        const auto payload=source.read_payload(tensor_bytes);CHECK(source.n_bytes()==scalar+large+tensor_bytes);
        cpu_tensor tensor(tensor_bytes);source.stage_tensor_payload(tensor.tensor,payload,0,0,tensor_bytes);
        std::vector<unsigned char> actual(tensor_bytes);ggml_backend_tensor_get(tensor.tensor,actual.data(),0,actual.size());
        CHECK(std::equal(actual.begin(),actual.end(),expected.begin()+scalar+large));
        unsigned char tail[trailer];source.read(tail,trailer);CHECK(std::equal(tail,tail+trailer,expected.end()-trailer));
        CHECK(reader->metrics().read_at_calls-before==4); // 2 scalar refills + large direct + post-payload refill
        bool published=false;source.on_commit([&]{published=true;});CHECK(!published);
        source.prepare_publication();source.commit();CHECK(published);CHECK(source.n_bytes()==total);
        rejects([&]{source.read(tail,1);});
    }
    {
        std::shared_ptr<stream_reader> reader=stream_reader::open(path.u8string(),result,o);
        llama_io_read_storage source(reader,path.u8string(),true,11,17);
        unsigned char out[17];source.read(out,16);source.read(out+16,1);CHECK(std::equal(out,out+17,expected.begin()+11));
        CHECK(reader->metrics().read_at_calls==1);rejects([&]{source.read(out,1);});
        rejects([&]{source.read_payload(1);});CHECK(source.n_bytes()==17);
        rejects([&]{source.read(out,SIZE_MAX);});CHECK(source.n_bytes()==17);
    }
    {
        std::shared_ptr<stream_reader> reader=stream_reader::open(path.u8string(),result,o);llama_io_read_storage source(reader,path.u8string(),true);
        unsigned char byte;source.read(&byte,1);const auto count=reader->metrics().read_at_calls;
        source.read_payload(7);source.read(&byte,1);CHECK(byte==expected[8]);CHECK(reader->metrics().read_at_calls==count+1);
        source.cancel();rejects([&]{source.read(&byte,1);});rejects([&]{source.prepare_publication();});rejects([&]{source.commit();});
    }
    {
        // Absolute line alignment is independent of a nonzero view origin;
        // both cachelines are clipped to this twelve-byte logical frame.
        std::shared_ptr<stream_reader> reader=stream_reader::open(path.u8string(),result,o);llama_io_read_storage source(reader,path.u8string(),true,65530,12);
        unsigned char out[12];source.read(out,2);source.read(out+2,4);CHECK(reader->metrics().read_at_calls==1);
        source.read(out+6,1);CHECK(reader->metrics().read_at_calls==2);source.read(out+7,5);
        CHECK(std::equal(out,out+12,expected.begin()+65530));CHECK(reader->metrics().read_at_calls==2);
        rejects([&]{source.read(out,1);});
    }
    {
        std::shared_ptr<stream_reader> reader=stream_reader::open(path.u8string(),result,o);llama_io_read_storage source(reader,path.u8string(),true,65535,4);
        unsigned char out[4];source.read(out,2);CHECK(reader->metrics().read_at_calls==1); // straddle: exact direct read
        source.read(out+2,1);CHECK(reader->metrics().read_at_calls==2);source.read(out+3,1);
        CHECK(std::equal(out,out+4,expected.begin()+65535));CHECK(reader->metrics().read_at_calls==2);
    }
    {
        constexpr size_t leaf=8*1024*1024;const auto boundary=root/"leaf-boundary.bin";auto b=options(root,leaf+33);stream_result framed;
        std::vector<unsigned char> input(leaf+33);for(size_t i=0;i<input.size();++i)input[i]=pattern(i);
        {auto writer=stream_writer::create((root/"leaf-boundary.new").u8string(),b);writer->append(input.data(),input.size());framed=writer->finish();writer->publish_as(boundary.u8string());}
        std::shared_ptr<stream_reader> reader=stream_reader::open(boundary.u8string(),framed,b);llama_io_read_storage source(reader,boundary.u8string(),true,leaf-2,5);
        unsigned char out[5];source.read(out,1);source.read(out+1,1);CHECK(reader->metrics().read_at_calls==1);
        source.read(out+2,1);CHECK(reader->metrics().read_at_calls==2);source.read(out+3,2);
        CHECK(std::equal(out,out+5,input.begin()+leaf-2));CHECK(reader->metrics().read_at_calls==2);
        rejects([&]{source.read(out,1);});
    }
    {
        std::atomic<bool> cancel{false};auto c=o;c.abort=aborted;c.abort_data=&cancel;
        std::shared_ptr<stream_reader> reader=stream_reader::open(path.u8string(),result,c);llama_io_read_storage source(reader,path.u8string(),true);
        unsigned char byte;source.read(&byte,1);bool published=false;source.on_commit([&]{published=true;});cancel=true;
        // Already authenticated cache bytes may be consumed; final publication
        // MUST still observe the abort and leave the logical epoch unpublished.
        rejects([&]{source.prepare_publication();});CHECK(!published);
    }
    {
        // Unfinished metadata is abandoned, not flushed by the destructor.
        const auto temporary=root/"abandoned.new";auto writer=stream_writer::create(temporary.u8string(),options(root,0));
        {llama_io_write_storage sink(*writer);sink.write(expected.data(),13);CHECK(sink.n_bytes()==13);}
        const auto empty=writer->finish();CHECK(empty.logical_bytes==0);writer->cancel_and_drain();writer.reset();CHECK(!fs::exists(temporary));
    }
    {
        const auto temporary=root/"poison.new";auto writer=stream_writer::create(temporary.u8string(),options(root,1));
        {llama_io_write_storage sink(*writer);sink.write(expected.data(),2);CHECK(sink.n_bytes()==2);
            rejects([&]{sink.finish_metadata();});rejects([&]{sink.write(expected.data(),1);});rejects([&]{sink.finish_metadata();});}
        writer->cancel_and_drain();writer.reset();CHECK(!fs::exists(temporary));
    }
    {
        auto writer=stream_writer::create((root/"ticket.new").u8string(),options(root,1));
        const auto before=shared_workspace().snapshot().reserved_bytes;
        auto occupied=shared_workspace().try_acquire(workspace_limit_bytes-before-65536);CHECK(bool(occupied));
        const auto held=shared_workspace().snapshot().reserved_bytes;rejects([&]{llama_io_write_storage sink(*writer);});
        CHECK(shared_workspace().snapshot().reserved_bytes==held);occupied.reset();writer->cancel_and_drain();
    }
    {
        std::shared_ptr<stream_reader> reader=stream_reader::open(path.u8string(),result,o);const auto before=shared_workspace().snapshot().reserved_bytes;
        auto occupied=shared_workspace().try_acquire(workspace_limit_bytes-before-1024*1024-65536);CHECK(bool(occupied));
        const auto held=shared_workspace().snapshot().reserved_bytes;rejects([&]{llama_io_read_storage source(reader,path.u8string(),true);});
        CHECK(shared_workspace().snapshot().reserved_bytes==held);occupied.reset();
    }
    {
        // Cache validity is never published from an unauthenticated refill.
        {std::fstream file(path,std::ios::in|std::ios::out|std::ios::binary);unsigned char byte=0;
            file.read(reinterpret_cast<char*>(&byte),1);CHECK(bool(file));byte^=1;file.seekp(0);file.write(reinterpret_cast<char*>(&byte),1);file.flush();CHECK(bool(file));}
        std::shared_ptr<stream_reader> reader=stream_reader::open(path.u8string(),result,o);llama_io_read_storage source(reader,path.u8string(),true);
        unsigned char destination=0xa5;rejects([&]{source.read(&destination,1);});CHECK(destination==0xa5 && source.n_bytes()==0);
    }
    CHECK(shared_workspace().snapshot().reserved_bytes==baseline);CHECK(shared_workspace().snapshot().peak_reserved_bytes<=workspace_limit_bytes);
    std::cout<<"PASS storage_io_adapters checks="<<checks<<" scalar_calls="<<scalar<<" scalar_source_reads=2 no_GPU=true\n";return 0;
}catch(const std::exception &e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
