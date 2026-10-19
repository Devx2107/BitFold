#include "core/engine.h"
#include "core/bitio.h"
#include "core/crc32.h"
#include "core/format.h"
#include "platform/windows_files.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <vector>

using namespace bitfold;
using Bytes = std::vector<std::uint8_t>;
namespace {
int tests = 0;
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
template<class F> void test(const char* name, F body) {
    body(); ++tests; std::cout << "PASS " << name << '\n';
}
struct MemoryFiles;
struct MemoryInput : Input {
    MemoryFiles& files;
    std::size_t position = 0;
    explicit MemoryInput(MemoryFiles& f) : files(f) {}
    std::size_t read(std::uint8_t* data, std::size_t capacity) override;
    void rewind() override;
    std::uint64_t size() const override;
};
struct MemoryOutput : Output {
    MemoryFiles& files;
    explicit MemoryOutput(MemoryFiles& f) : files(f) {}
    void write(const std::uint8_t* data, std::size_t size) override;
    void finish() override;
    void publish() override;
    bool discard() noexcept override;
    std::filesystem::path temporaryPath() const override { return L"owned-test.tmp"; }
};
struct MemoryFiles : FileService {
    Bytes input, temporary, published;
    bool exists = false, outputCreated = false, didPublish = false, discarded = false;
    bool readFailure = false, writeFailure = false, finishFailure = false, publishFailure = false, cleanupFailure = false;
    bool changeOnRewind = false, lateCollision = false;
    std::size_t readChunk = BufferSize;
    std::unique_ptr<Input> openInput(const std::filesystem::path&) override { return std::make_unique<MemoryInput>(*this); }
    void validateDestination(const std::filesystem::path&, const std::filesystem::path&) override {
        if (exists) throw Error(ErrorCode::OutputExists, "exists");
    }
    std::unique_ptr<Output> createOutput(const std::filesystem::path&) override {
        outputCreated = true; return std::make_unique<MemoryOutput>(*this);
    }
};
std::size_t MemoryInput::read(std::uint8_t* data, std::size_t capacity) {
    if (files.readFailure) throw Error(ErrorCode::ReadFailed, "injected read failure");
    auto n = (std::min)({capacity, files.readChunk, files.input.size() - position});
    if (n) std::copy_n(files.input.data() + position, n, data);
    position += n; return n;
}
void MemoryInput::rewind() {
    position = 0;
    if (files.changeOnRewind && !files.input.empty()) std::reverse(files.input.begin(), files.input.end());
}
std::uint64_t MemoryInput::size() const { return files.input.size(); }
void MemoryOutput::write(const std::uint8_t* data, std::size_t size) {
    if (files.writeFailure) {
        files.temporary.insert(files.temporary.end(), data, data + size / 2);
        throw Error(ErrorCode::WriteFailed, "injected partial write/disk full");
    }
    files.temporary.insert(files.temporary.end(), data, data + size);
}
void MemoryOutput::finish() { if (files.finishFailure) throw Error(ErrorCode::WriteFailed, "injected flush/close failure"); }
void MemoryOutput::publish() {
    if (files.lateCollision) throw Error(ErrorCode::OutputExists, "destination appeared");
    if (files.publishFailure) throw Error(ErrorCode::FinalizeFailed, "injected rename failure");
    files.published = files.temporary; files.temporary.clear(); files.didPublish = true;
}
bool MemoryOutput::discard() noexcept {
    files.discarded = true;
    if (files.cleanupFailure) return false;
    files.temporary.clear(); return true;
}
OperationResult run(MemoryFiles& f, bool decode = false, ProgressCallback cb = {}) {
    std::atomic_bool cancel{false};
    return runOperation(decode, L"input", L"output", cb, cancel, f);
}
Bytes compressBytes(const Bytes& data) {
    MemoryFiles f; f.input = data;
    auto r = run(f);
    require(r.status == Status::Success, "compression failed");
    require(r.outputBytes == f.published.size(), "wrong result size");
    return f.published;
}
void roundtrip(const Bytes& data) {
    MemoryFiles f; f.input = compressBytes(data);
    require(f.input == compressBytes(data), "nondeterministic output");
    auto result = run(f, true);
    require(result.status == Status::Success, "decompression failed");
    require(f.published == data, "round-trip mismatch");
}
void refreshHeaderCrc(Bytes& data) {
    Crc32 crc; crc.update(data.data(), 2072);
    for (unsigned i = 0; i < 4; ++i) data[2072 + i] = static_cast<std::uint8_t>(crc.value() >> (8 * i));
}
void reject(const Bytes& archive, ErrorCode code = ErrorCode::None) {
    MemoryFiles f; f.input = archive;
    auto result = run(f, true);
    require(result.status == Status::Failed, "invalid archive accepted");
    if (code != ErrorCode::None) require(result.error == code, "unexpected error code");
    require(!f.didPublish && f.temporary.empty(), "failed decode left output");
}
Bytes fileBytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(file), {});
}
void writeFile(const std::filesystem::path& path, const Bytes& data) {
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    file.close(); require(bool(file), "fixture write failed");
}
}
int main() {
    try {
        test("CRC standard check vector", [] {
            const std::string s = "123456789"; Crc32 crc;
            crc.update(reinterpret_cast<const std::uint8_t*>(s.data()), s.size());
            require(crc.value() == 0xcbf43926, "wrong CRC polynomial/initialization");
            require(Crc32{}.value() == 0, "wrong empty CRC");
        });
        test("known weighted length and prefix property", [] {
            Frequencies f{}; f[0]=5; f[1]=9; f[2]=12; f[3]=13; f[4]=16; f[5]=45;
            auto tree = buildTree(f);
            require(encodedBitCount(f, tree) == 224, "wrong weighted path length");
            require(tree.nodes[static_cast<std::size_t>(tree.root)].frequency == 100, "wrong root weight");
            for (int a=0; a<6; ++a) for(int b=0; b<6; ++b) if(a != b) {
                const auto& x=tree.codes[a]; const auto& y=tree.codes[b];
                require(x.size()>y.size() || !std::equal(x.begin(), x.end(), y.begin()), "code is a prefix");
            }
        });
        test("deterministic tie ordering", [] {
            Frequencies f{}; f[0]=f[1]=f[2]=f[3]=1; auto tree=buildTree(f);
            require(tree.codes[0] == Code({0,0}) && tree.codes[1] == Code({0,1}) &&
                    tree.codes[2] == Code({1,0}) && tree.codes[3] == Code({1,1}), "tie ordering changed");
        });
        test("codes longer than 64 bits", [] {
            Frequencies f{}; f[0]=1; f[1]=1;
            for(std::size_t i=2; i<70; ++i) f[i]=f[i-1]+f[i-2];
            auto tree=buildTree(f);
            require(tree.codes[0].size()>64, "long code truncated");
        });
        test("checked arithmetic", [] {
            bool sum=false, product=false;
            try { checkedAdd(UINT64_MAX, 1); } catch(const Error& e) { sum=e.code==ErrorCode::Overflow; }
            try { checkedMultiply(UINT64_MAX, 2); } catch(const Error& e) { product=e.code==ErrorCode::Overflow; }
            require(sum && product, "overflow not detected");
        });
        test("64-bit header counters above 4 GiB", [] {
            Header h; h.originalSize=(std::uint64_t{1}<<32)+17; h.frequencies[42]=h.originalSize;
            h.payloadBits=h.originalSize;
            MemoryFiles f; auto raw=serializeHeader(h); f.input.assign(raw.begin(),raw.end());
            MemoryInput input(f); auto restored=readHeader(input);
            require(restored.originalSize==h.originalSize && restored.frequencies==h.frequencies,"counter truncation");
            require(validateHeader(restored,archiveSize(h)).root>=0,"large synthetic header rejected");
        });
        test("MSB-first bit packing across byte boundary", [] {
            MemoryFiles f; MemoryOutput output(f); BitWriter writer(output);
            writer.write({1,0,1}); writer.write({1,0,0,1,1,1}); writer.finish();
            require(f.temporary == Bytes({0xb3, 0x80}), "incorrect bit ordering/padding");
            f.input=f.temporary; MemoryInput input(f); BitReader reader(input, 9);
            for (auto bit : Code{1,0,1,1,0,0,1,1,1}) require(reader.read()==bool(bit), "bit read mismatch");
            reader.finish();
        });
        test("empty round-trip", [] { roundtrip({}); });
        test("one byte round-trip", [] { roundtrip({0xff}); });
        test("all symbols and embedded NUL", [] { Bytes d; for(int i=0;i<256;++i)d.push_back(static_cast<std::uint8_t>(i)); roundtrip(d); });
        test("single symbol and chunk boundaries", [] {
            for(auto n : {7,8,9,65535,65536,65537,200000}) roundtrip(Bytes(static_cast<std::size_t>(n), 0x42));
        });
        test("seeded random corpus", [] {
            std::mt19937 rng(12345);
            for(auto n : {2,3,10,255,4096,65537,150000}) {
                Bytes d(static_cast<std::size_t>(n)); for(auto& b:d)b=static_cast<std::uint8_t>(rng()); roundtrip(d);
            }
        });
        test("independent golden ABBA archive", [] {
            auto archive=compressBytes({'A','B','B','A'});
            // Independently generated with Python struct + zlib (see golden_reference.py).
            Bytes expected(HeaderSize + 1, 0);
            expected[0]='H'; expected[1]='U'; expected[2]='F'; expected[3]='1';
            expected[4]=4; expected[12]=4; expected[20+65*8]=2; expected[20+66*8]=2;
            const std::uint8_t trailer[] = {0x6b, 0xe5, 0x66, 0xb2, 0x99, 0xf0, 0xdf, 0xc3};
            std::copy(std::begin(trailer), std::end(trailer), expected.begin()+2068);
            expected[HeaderSize]=0x60;
            require(archive==expected, "golden archive mismatch");
        });
        test("short reads are supported", [] {
            MemoryFiles f; f.input=compressBytes(Bytes(999, 17)); f.readChunk=3;
            require(run(f,true).status==Status::Success && f.published==Bytes(999,17), "short read failure");
        });
        const auto good=compressBytes({'A','B','B','A'});
        test("truncated header and payload", [&] {
            for(std::size_t n : {std::size_t(0),std::size_t(3),std::size_t(100),HeaderSize-1,HeaderSize})
                reject(Bytes(good.begin(),good.begin()+n));
        });
        test("wrong magic and unsupported version", [&] {
            auto a=good; a[0]='X'; reject(a,ErrorCode::InvalidFormat);
            a=good; a[3]='2'; reject(a,ErrorCode::UnsupportedVersion);
        });
        test("header checksum", [&] { auto a=good; a[100]^=1; reject(a,ErrorCode::ChecksumMismatch); });
        test("frequency sum validation", [&] { auto a=good; a[4]=5; refreshHeaderCrc(a); reject(a,ErrorCode::InvalidFormat); });
        test("bit count validation", [&] { auto a=good; a[12]=5; refreshHeaderCrc(a); reject(a,ErrorCode::InvalidFormat); });
        test("frequency overflow", [&] {
            auto a=good; std::fill(a.begin()+20, a.begin()+28, std::uint8_t{255}); refreshHeaderCrc(a); reject(a,ErrorCode::Overflow);
        });
        test("content CRC catches reordered symbols", [&] {
            auto a=good; a[HeaderSize]=0x90; reject(a,ErrorCode::ChecksumMismatch);
        });
        test("padding and trailing bytes", [&] {
            auto a=good; a.back() |= 1; reject(a,ErrorCode::InvalidFormat);
            a=good; a.push_back(0); reject(a,ErrorCode::InvalidFormat);
        });
        test("single symbol invalid bit", [] { auto a=compressBytes({42}); a.back()=0x80; reject(a,ErrorCode::InvalidFormat); });
        test("empty checksum validation", [] { auto a=compressBytes({}); a[2068]=1; refreshHeaderCrc(a); reject(a,ErrorCode::InvalidFormat); });
        test("deterministic bit mutations", [&] {
            for(std::size_t i=0;i<good.size();++i) { auto a=good; a[i]^=1; reject(a); }
        });
        test("existing output remains intact", [] {
            MemoryFiles f; f.exists=true; f.published={1,2,3};
            require(run(f).error==ErrorCode::OutputExists && f.published==Bytes({1,2,3}) && !f.outputCreated, "overwrite allowed");
        });
        test("read failure", [] { MemoryFiles f; f.readFailure=true; require(run(f).error==ErrorCode::ReadFailed && !f.outputCreated,"read error missed"); });
        test("partial write disk-full cleanup", [] {
            MemoryFiles f; f.input={1,2,3}; f.writeFailure=true;
            require(run(f).error==ErrorCode::WriteFailed && f.discarded && f.temporary.empty(), "write failure cleanup failed");
        });
        test("flush or close failure cleanup", [] {
            MemoryFiles f; f.finishFailure=true;
            require(run(f).error==ErrorCode::WriteFailed && f.discarded && !f.didPublish, "finish error missed");
        });
        test("publication failure cleanup", [] {
            MemoryFiles f; f.publishFailure=true;
            require(run(f).error==ErrorCode::FinalizeFailed && f.discarded && !f.didPublish, "rename error missed");
        });
        test("late destination race", [] {
            MemoryFiles f; f.lateCollision=true; f.published={99};
            require(run(f).error==ErrorCode::OutputExists && f.published==Bytes({99}) && f.discarded, "race overwrote destination");
        });
        test("cleanup failure reports owned path", [] {
            MemoryFiles f; f.writeFailure=true; f.cleanupFailure=true;
            require(run(f).leftoverTemporary==std::filesystem::path(L"owned-test.tmp"), "cleanup path missing");
        });
        test("same-histogram input modification", [] {
            MemoryFiles f; f.input={1,2,3,4}; f.changeOnRewind=true;
            require(run(f).error==ErrorCode::InputChanged && f.discarded, "second-pass CRC not checked");
        });
        test("callback failure cleanup", [] {
            MemoryFiles f; f.input={1,2};
            auto r=run(f,false,[](const Progress& p){ if(p.stage==Stage::Encoding) throw std::runtime_error("callback"); });
            require(r.error==ErrorCode::CallbackFailed && f.discarded,"callback failure missed");
        });
        test("cancellation at every active stage", [] {
            for(auto stage : {Stage::Scanning,Stage::Encoding,Stage::Decoding,Stage::Verifying,Stage::Finalizing}) {
                MemoryFiles f; f.input=stage==Stage::Decoding?compressBytes(Bytes(9000,42)):Bytes(9000,42);
                std::atomic_bool cancel{false};
                auto r=runOperation(stage==Stage::Decoding,L"in",L"out",[&](const Progress& p){if(p.stage==stage)cancel.store(true);},cancel,f);
                require(r.status==Status::Cancelled && !f.didPublish && f.temporary.empty(), "cancel published output");
            }
        });
        test("pre-cancel and post-commit cancellation", [] {
            MemoryFiles f; std::atomic_bool cancel{true};
            require(runOperation(false,L"in",L"out",{},cancel,f).status==Status::Cancelled && !f.outputCreated,"pre-cancel missed");
            cancel=false;
            auto r=runOperation(false,L"in",L"out",[&](const Progress& p){ if(p.stage==Stage::Complete){ cancel=true; throw 1; } },cancel,f);
            require(r.status==Status::Success && f.didPublish, "late cancel changed committed result");
        });
        test("progress is monotonic and only completes after commit", [] {
            MemoryFiles f; f.input=Bytes(100000,11); int last=-1;
            auto r=run(f,false,[&](const Progress& p) {
                require(p.percent>=last && p.percent<=100,"nonmonotonic progress"); last=p.percent;
                if(p.percent==100) require(f.didPublish,"reported 100 before commit");
            });
            require(r.status==Status::Success && last==100,"completion progress missing");
        });
        test("native output filename validation precedes file creation", [] {
            const auto directory=std::filesystem::temp_directory_path() /
                (L"BitFold-name-test-"+std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directory(directory);
            struct Cleanup { std::filesystem::path p; ~Cleanup(){std::error_code e; std::filesystem::remove_all(p,e);} } cleanup{directory};
            const auto source=directory/L"source.bin"; writeFile(source,{1,2,3}); std::atomic_bool cancel{false};
            for (const auto* name : {L"output.huf ",L"output.huf."}) {
                const auto result=compress(source,directory/name,{},cancel);
                require(result.status==Status::Failed && result.error==ErrorCode::InvalidPath,"unusable output name accepted");
                require(result.message.find("space or a period")!=std::string::npos,"unhelpful trailing-name error");
            }
            const auto limit=outputNameLimit(directory);
            const auto result=compress(source,directory/std::wstring(limit+1,L'x'),{},cancel);
            require(result.error==ErrorCode::InvalidPath && result.message.find("too long")!=std::string::npos,"long output name not rejected clearly");
            require(std::distance(std::filesystem::directory_iterator(directory),std::filesystem::directory_iterator{})==1,"invalid name created output or a temporary file");
            require(fileBytes(source)==Bytes({1,2,3}),"validation modified source");
        });
        test("native Unicode paths, overwrite, missing file and destination race", [] {
            const auto directory=std::filesystem::temp_directory_path() /
                (L"BitFold-test-"+std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directory(directory);
            struct Cleanup { std::filesystem::path p; ~Cleanup(){std::error_code e; std::filesystem::remove_all(p,e);} } cleanup{directory};
            const auto source=directory/L"sample-\u03bb-\u6587 text.bin", archive=directory/L"archive.huf", restored=directory/L"restored.bin";
            const Bytes data={0,1,2,3,255,0,10,13}; writeFile(source,data);
            std::atomic_bool cancel{false};
            require(compress(source,archive,{},cancel).status==Status::Success,"native compression failed");
            require(decompress(archive,restored,{},cancel).status==Status::Success,"native decompression failed");
            require(fileBytes(restored)==data,"native restored bytes differ");
            require(compress(source,archive,{},cancel).error==ErrorCode::OutputExists,"native overwrite allowed");
            require(compress(source,source,{},cancel).error==ErrorCode::OutputExists,"same-path overwrite allowed");
            const auto alias=directory/L"hardlink.bin";
            std::filesystem::create_hard_link(source,alias);
            require(compress(source,alias,{},cancel).error==ErrorCode::OutputExists,"hardlink overwrite allowed");
            {
                auto files=nativeFileService(); auto held=files->openInput(source);
                std::ofstream writer(source,std::ios::binary|std::ios::trunc);
                require(!writer,"source lock permitted concurrent writes");
            }
            require(fileBytes(source)==data,"source changed under read lock");
            require(compress(directory/L"missing",directory/L"new",{},cancel).error==ErrorCode::OpenFailed,"missing file accepted");
            require(compress(source,directory/L"missing"/L"new",{},cancel).error==ErrorCode::InvalidPath,"missing directory accepted");
            auto race=directory/L"race.huf";
            auto r=compress(source,race,[&](const Progress& p){if(p.stage==Stage::Finalizing)writeFile(race,{77});},cancel);
            require(r.status==Status::Failed && fileBytes(race)==Bytes({77}),"native race overwrote file");
            for(const auto& entry:std::filesystem::directory_iterator(directory))
                require(entry.path().extension()!=L".tmp","native temporary file leaked");
        });
        std::cout << tests << " test groups passed.\n";
        return 0;
    } catch(const std::exception& e) { std::cerr << "FAIL after " << tests << " groups: " << e.what() << '\n'; return 1; }
}
