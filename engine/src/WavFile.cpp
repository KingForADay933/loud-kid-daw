// LKA Campus engine. AGPLv3. See LICENSE.md at the repo root.
#include "WavFile.h"

namespace campus::engine
{
namespace
{
    int bytesPerSample (WavFileWriter::Format f) { return f == WavFileWriter::Format::float32 ? 4 : 3; }
}

bool WavFileWriter::open (const juce::File& f, double sampleRate, int numChannels, Format fmt)
{
    close();
    file = f;
    rate = sampleRate;
    channels = numChannels;
    format = fmt;
    frames = 0;

    file.getParentDirectory().createDirectory();
    file.deleteFile();
    stream = std::make_unique<juce::FileOutputStream> (file, 1 << 16);
    if (stream->failedToOpen())
    {
        stream.reset();
        return false;
    }
    scratch.resize ((size_t) (numChannels * bytesPerSample (format) * 8192));
    return writeHeader() && updateHeader();
}

bool WavFileWriter::writeHeader()
{
    const int bps = bytesPerSample (format);
    const auto dataBytes = (uint32_t) juce::jmin<int64_t> (frames * channels * bps, 0xffffffffLL - 64);
    auto& s = *stream;
    s.write ("RIFF", 4);
    s.writeInt ((int) (36 + dataBytes));
    s.write ("WAVE", 4);
    s.write ("fmt ", 4);
    s.writeInt (16);
    s.writeShort ((short) (format == Format::float32 ? 3 : 1));
    s.writeShort ((short) channels);
    s.writeInt ((int) rate);
    s.writeInt ((int) rate * channels * bps);
    s.writeShort ((short) (channels * bps));
    s.writeShort ((short) (bps * 8));
    s.write ("data", 4);
    s.writeInt ((int) dataBytes);
    return s.getStatus().wasOk();
}

bool WavFileWriter::write (const float* const* ch, int numFrames)
{
    if (stream == nullptr) return false;
    const int bps = bytesPerSample (format);
    const int maxChunk = (int) (scratch.size() / (size_t) (channels * bps));
    int done = 0;
    while (done < numFrames)
    {
        const int n = juce::jmin (maxChunk, numFrames - done);
        char* out = scratch.data();
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < channels; ++c)
            {
                const float x = ch[c] != nullptr ? ch[c][done + i] : 0.0f;
                if (format == Format::float32)
                {
                    std::memcpy (out, &x, 4); // Windows and Linux x86/ARM are little-endian
                    out += 4;
                }
                else
                {
                    const auto v = (int32_t) juce::jlimit (-8388608.0, 8388607.0, std::round ((double) x * 8388608.0));
                    out[0] = (char) (v & 0xff);
                    out[1] = (char) ((v >> 8) & 0xff);
                    out[2] = (char) ((v >> 16) & 0xff);
                    out += 3;
                }
            }
        }
        if (! stream->write (scratch.data(), (size_t) (out - scratch.data())))
            return false;
        done += n;
        frames += n;
    }
    return true;
}

bool WavFileWriter::writeSilence (int numFrames)
{
    std::vector<float> zeros ((size_t) juce::jmin (numFrames, 8192), 0.0f);
    std::vector<const float*> ptrs ((size_t) channels, zeros.data());
    while (numFrames > 0)
    {
        const int n = juce::jmin (numFrames, (int) zeros.size());
        if (! write (ptrs.data(), n)) return false;
        numFrames -= n;
    }
    return true;
}

bool WavFileWriter::updateHeader()
{
    if (stream == nullptr) return false;
    const auto end = stream->getPosition();
    if (! stream->setPosition (0)) return false;
    writeHeader();
    if (! stream->setPosition (end)) return false;
    stream->flush(); // on Windows this also calls FlushFileBuffers
    return stream->getStatus().wasOk();
}

bool WavFileWriter::close()
{
    if (stream == nullptr) return true;
    const bool ok = updateHeader();
    stream.reset();
    return ok;
}

//==============================================================================
WavInspection inspectWav (const juce::File& file)
{
    WavInspection r;
    juce::FileInputStream in (file);
    if (in.failedToOpen()) { r.error = "cannot open"; return r; }

    char tag[4];
    auto readTag = [&] { return in.read (tag, 4) == 4; };
    if (! readTag() || std::memcmp (tag, "RIFF", 4) != 0) { r.error = "no RIFF"; return r; }
    in.readInt();
    if (! readTag() || std::memcmp (tag, "WAVE", 4) != 0) { r.error = "no WAVE"; return r; }

    int64_t dataOffset = -1, dataBytes = 0;
    while (! in.isExhausted())
    {
        if (! readTag()) break;
        const auto size = (int64_t) (uint32_t) in.readInt();
        const auto next = in.getPosition() + size + (size & 1);
        if (std::memcmp (tag, "fmt ", 4) == 0)
        {
            r.formatTag = (uint16_t) in.readShort();
            r.channels = in.readShort();
            r.sampleRate = (double) in.readInt();
            in.readInt();
            in.readShort();
            r.bitsPerSample = in.readShort();
        }
        else if (std::memcmp (tag, "data", 4) == 0)
        {
            dataOffset = in.getPosition();
            dataBytes = size;
            break;
        }
        in.setPosition (next);
    }

    if (dataOffset < 0 || r.channels <= 0 || r.bitsPerSample <= 0) { r.error = "no fmt or data chunk"; return r; }
    const int64_t frameBytes = r.channels * (r.bitsPerSample / 8);
    r.framesInHeader = dataBytes / frameBytes;
    r.framesOnDisk = (file.getSize() - dataOffset) / frameBytes;
    r.parsed = true;
    return r;
}
}
