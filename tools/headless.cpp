// sunny-headless <rom> <out.png> [frames=600]
// Boots a ROM with melonDS (FreeBIOS + generated firmware, direct boot), runs N
// frames as fast as possible and writes both screens stacked (256x384) to a PNG.
// Exit code: 0 if any non-black pixel was produced, 1 if all black, 2 on error.
#include <QCoreApplication>
#include <QFileInfo>
#include <QImage>
#include <QStringList>

#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "Args.h"
#include "GPU3D_Soft.h"
#include "NDS.h"
#include "NDSCart.h"
#include "SPU.h"

#include "core/RomLoader.h"

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() < 3) {
        std::fprintf(stderr, "usage: sunny-headless <rom> <out.png> [frames=600]\n");
        return 2;
    }
    const QString romPath = args.at(1);
    const QString outPath = args.at(2);
    int frames = 600;
    if (args.size() >= 4) {
        bool ok = false;
        frames = args.at(3).toInt(&ok);
        if (!ok || frames <= 0) {
            std::fprintf(stderr, "invalid frame count: %s\n", qPrintable(args.at(3)));
            return 2;
        }
    }

    QString err;
    const QByteArray rom = Sunny::loadRom(romPath, &err);
    if (rom.isEmpty()) {
        std::fprintf(stderr, "failed to load ROM: %s\n", qPrintable(err));
        return 2;
    }
    if (!Sunny::hasValidNdsHeader(rom)) {
        std::fprintf(stderr, "not a valid DS ROM (header checksum mismatch)\n");
        return 2;
    }

    melonDS::NDSArgs ndsArgs; // FreeBIOS, generated firmware, soft renderer, JIT
    ndsArgs.OutputSampleRate = 48000;
    auto nds = std::make_unique<melonDS::NDS>(std::move(ndsArgs), nullptr);

    const auto len = static_cast<melonDS::u32>(rom.size());
    auto buf = std::make_unique<melonDS::u8[]>(len);
    std::memcpy(buf.get(), rom.constData(), len);
    auto cart = melonDS::NDSCart::ParseROM(std::move(buf), len, nullptr, std::nullopt);
    if (!cart) {
        std::fprintf(stderr, "melonDS could not parse the ROM\n");
        return 2;
    }

    const std::string romName = QFileInfo(romPath).fileName().toStdString();
    nds->SetNDSCart(std::move(cart));
    nds->Reset();
    nds->SetupDirectBoot(romName);
    nds->Start();

    std::vector<melonDS::s16> audio(4096 * 2);
    for (int i = 0; i < frames && nds->IsRunning(); ++i) {
        nds->SetKeyMask(0xFFF);
        nds->RunFrame();
        // Drain audio so the SPU ring buffer doesn't fill up.
        while (nds->SPU.ReadOutput(audio.data(), 4096) > 0) {}
    }

    const int fb = nds->GPU.FrontBuffer;
    const melonDS::u32* top = nds->GPU.Framebuffer[fb][0].get();
    const melonDS::u32* bottom = nds->GPU.Framebuffer[fb][1].get();
    if (!top || !bottom) {
        std::fprintf(stderr, "no framebuffer available\n");
        return 2;
    }

    QImage img(256, 384, QImage::Format_RGB32);
    std::memcpy(img.scanLine(0), top, 256 * 192 * 4);
    std::memcpy(img.scanLine(192), bottom, 256 * 192 * 4);
    // Force opaque alpha so the PNG looks right in every viewer.
    img = img.convertToFormat(QImage::Format_RGB888);

    if (!img.save(outPath, "PNG")) {
        std::fprintf(stderr, "failed to write %s\n", qPrintable(outPath));
        return 2;
    }

    bool nonBlack = false;
    for (int i = 0; i < 256 * 192 && !nonBlack; ++i)
        nonBlack = (top[i] & 0x00FFFFFF) != 0 || (bottom[i] & 0x00FFFFFF) != 0;

    std::printf("%s: %d frames, %s\n", qPrintable(outPath), frames, nonBlack ? "non-black" : "all black");
    return nonBlack ? 0 : 1;
}
