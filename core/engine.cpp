#include "engine.h"
#include "bitio.h"
#include "crc32.h"
#include "format.h"
#include <chrono>
#include <utility>

namespace bitfold {
const char* stageName(Stage s) {
    switch (s) {
    case Stage::Scanning: return "Scanning";
    case Stage::Encoding: return "Encoding";
    case Stage::Decoding: return "Decoding";
    case Stage::Verifying: return "Verifying";
    case Stage::Finalizing: return "Finalizing";
    case Stage::Complete: return "Complete";
    }
    return "Working";
}
namespace {
using Clock = std::chrono::steady_clock;
class Reporter {
    const ProgressCallback& callback_;
    const std::atomic_bool& cancel_;
    Clock::time_point last_{};
    Stage stage_ = Stage::Complete;
public:
    Reporter(const ProgressCallback& cb, const std::atomic_bool& cancel) : callback_(cb), cancel_(cancel) {}
    void check() const {
        if (cancel_.load(std::memory_order_relaxed)) throw Error(ErrorCode::Cancelled, "Operation cancelled.");
    }
    void report(Stage stage, std::uint64_t done, std::uint64_t total, int base, int span) {
        check();
        const auto now = Clock::now();
        if (callback_ && (stage != stage_ || now - last_ >= std::chrono::milliseconds(100))) {
            const int percent = base + (total ? static_cast<int>(static_cast<long double>(done) / total * span) : span);
            try { callback_({stage, done, total, percent}); }
            catch (...) { throw Error(ErrorCode::CallbackFailed, "The progress callback failed."); }
            last_ = now; stage_ = stage;
        }
        check();
    }
};
Header scan(Input& input, Reporter& reporter) {
    Header header;
    Crc32 crc;
    std::array<std::uint8_t, BufferSize> buffer{};
    reporter.report(Stage::Scanning, 0, input.size(), 0, 50);
    for (;;) {
        reporter.check();
        const auto n = input.read(buffer.data(), buffer.size());
        if (!n) break;
        header.originalSize = checkedAdd(header.originalSize, n);
        if (header.originalSize > input.size()) throw Error(ErrorCode::InputChanged, "Input size changed while scanning.");
        for (std::size_t i = 0; i < n; ++i) {
            if (i % 4096 == 0) reporter.check();
            auto& f = header.frequencies[buffer[i]]; f = checkedAdd(f, 1);
        }
        crc.update(buffer.data(), n);
        reporter.report(Stage::Scanning, header.originalSize, input.size(), 0, 50);
    }
    if (header.originalSize != input.size()) throw Error(ErrorCode::InputChanged, "Input size changed while scanning.");
    header.contentCrc = crc.value();
    return header;
}
void encode(Input& input, Output& output, const Header& header, const Tree& tree, Reporter& reporter) {
    auto bytes = serializeHeader(header);
    output.write(bytes.data(), bytes.size());
    BitWriter writer(output);
    Crc32 crc;
    Frequencies frequencies{};
    std::uint64_t count = 0;
    std::array<std::uint8_t, BufferSize> buffer{};
    reporter.report(Stage::Encoding, 0, header.originalSize, 50, 49);
    for (;;) {
        reporter.check();
        const auto n = input.read(buffer.data(), buffer.size());
        if (!n) break;
        count = checkedAdd(count, n);
        if (count > header.originalSize) throw Error(ErrorCode::InputChanged, "Input changed between passes.");
        for (std::size_t i = 0; i < n; ++i) {
            if (i % 4096 == 0) reporter.check();
            const auto s = buffer[i];
            if (++frequencies[s] > header.frequencies[s]) throw Error(ErrorCode::InputChanged, "Input changed between passes.");
            writer.write(tree.codes[s]);
        }
        crc.update(buffer.data(), n);
        reporter.report(Stage::Encoding, count, header.originalSize, 50, 49);
    }
    writer.finish();
    reporter.report(Stage::Verifying, count, header.originalSize, 99, 0);
    if (count != header.originalSize || frequencies != header.frequencies || crc.value() != header.contentCrc || writer.bits() != header.payloadBits)
        throw Error(ErrorCode::InputChanged, "Input changed between the scanning and encoding passes.");
}
void decode(Input& input, Output& output, const Header& header, const Tree& tree, Reporter& reporter) {
    BitReader reader(input, header.payloadBits);
    Crc32 crc;
    Frequencies frequencies{};
    std::array<std::uint8_t, BufferSize> buffer{};
    std::size_t used = 0;
    reporter.report(Stage::Decoding, 0, header.originalSize, 0, 99);
    for (std::uint64_t count = 0; count < header.originalSize; ++count) {
        if (count % 4096 == 0) reporter.report(Stage::Decoding, count, header.originalSize, 0, 99);
        int node = tree.root;
        if (tree.nodes[static_cast<std::size_t>(node)].leaf()) {
            if (reader.read()) throw Error(ErrorCode::InvalidFormat, "Invalid single-symbol code.");
        } else {
            while (!tree.nodes[static_cast<std::size_t>(node)].leaf()) {
                const auto& current = tree.nodes[static_cast<std::size_t>(node)];
                node = reader.read() ? current.right : current.left;
            }
        }
        auto symbol = static_cast<std::uint8_t>(tree.nodes[static_cast<std::size_t>(node)].symbol);
        if (++frequencies[symbol] > header.frequencies[symbol])
            throw Error(ErrorCode::InvalidFormat, "Decoded frequencies exceed the header counts.");
        buffer[used++] = symbol;
        if (used == buffer.size()) {
            crc.update(buffer.data(), used); output.write(buffer.data(), used); used = 0;
        }
    }
    if (used) { crc.update(buffer.data(), used); output.write(buffer.data(), used); }
    reporter.report(Stage::Verifying, header.originalSize, header.originalSize, 99, 0);
    reader.finish();
    if (frequencies != header.frequencies) throw Error(ErrorCode::InvalidFormat, "Decoded frequencies do not match the header.");
    if (crc.value() != header.contentCrc) throw Error(ErrorCode::ChecksumMismatch, "Content checksum mismatch.");
}
}
OperationResult runOperation(bool decoding, const std::filesystem::path& inputPath,
                             const std::filesystem::path& outputPath, ProgressCallback progress,
                             const std::atomic_bool& cancel, FileService& files) {
    const auto started = Clock::now();
    OperationResult result;
    std::unique_ptr<Output> output;
    try {
        Reporter reporter(progress, cancel);
        reporter.check();
        files.validateDestination(inputPath, outputPath);
        auto input = files.openInput(inputPath);
        result.inputBytes = input->size();
        Header header;
        Tree tree;
        if (decoding) {
            header = readHeader(*input);
            tree = validateHeader(header, input->size());
        } else {
            header = scan(*input, reporter);
            tree = buildTree(header.frequencies);
            header.payloadBits = encodedBitCount(header.frequencies, tree);
            (void)archiveSize(header); // Validate output-size arithmetic before creating a file.
            input->rewind();
        }
        reporter.check();
        output = files.createOutput(outputPath);
        if (decoding) decode(*input, *output, header, tree, reporter);
        else encode(*input, *output, header, tree, reporter);
        reporter.report(Stage::Finalizing, 0, 0, 99, 0);
        output->finish();
        reporter.check();
        output->publish();
        result.status = Status::Success;
        result.outputBytes = decoding ? header.originalSize : archiveSize(header);
        result.message = "Completed successfully.";
        // Publication is the commit point. A late cancel/callback failure cannot undo success.
        if (progress) { try { progress({Stage::Complete, result.outputBytes, result.outputBytes, 100}); } catch (...) {} }
    } catch (const Error& e) {
        result.status = e.code == ErrorCode::Cancelled ? Status::Cancelled : Status::Failed;
        result.error = e.code; result.message = e.what();
    } catch (const std::exception& e) {
        result.status = Status::Failed; result.error = ErrorCode::InternalError; result.message = e.what();
    } catch (...) {
        result.status = Status::Failed; result.error = ErrorCode::InternalError; result.message = "Unexpected engine failure.";
    }
    if (result.status != Status::Success && output && !output->discard()) {
        result.leftoverTemporary = output->temporaryPath();
        result.message += " Temporary-file cleanup failed; remove the reported file manually.";
    }
    result.elapsedSeconds = std::chrono::duration<double>(Clock::now() - started).count();
    return result;
}
OperationResult compress(const std::filesystem::path& in, const std::filesystem::path& out,
                         ProgressCallback progress, const std::atomic_bool& cancel) {
    auto files = nativeFileService();
    return runOperation(false, in, out, std::move(progress), cancel, *files);
}
OperationResult decompress(const std::filesystem::path& in, const std::filesystem::path& out,
                           ProgressCallback progress, const std::atomic_bool& cancel) {
    auto files = nativeFileService();
    return runOperation(true, in, out, std::move(progress), cancel, *files);
}
}
