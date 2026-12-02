#include "lumen/core/songs/songwords.h"

namespace lumen::core::songs {

SongWords readSongWords(const QString &text, int linesPerSlide, const LinesFit &fits, const QString &fallbackTitle)
{
    SongWords out;
    auto parsed = parseTextSong(text, fallbackTitle, &out.trace);
    out.firstPlayed.assign(out.trace.parts.size(), -1);
    if (!parsed.ok()) {
        out.error = parsed.error().message;
        return out;
    }
    out.ok = true;
    out.song = std::move(parsed).value();

    // Each section's slides, split as the library stores them, with the
    // lines their words came from.
    out.slides.resize(out.song.sections.size());
    for (const TextPart &part : out.trace.parts) {
        if (part.kind != TextPart::Kind::Section || part.section < 0)
            continue;
        const ParsedSection &section = out.song.sections[std::size_t(part.section)];
        auto &slides = out.slides[std::size_t(part.section)];
        if (!slides.empty())
            continue;
        for (std::size_t b = 0; b < section.blocks.size(); ++b) {
            const std::vector<int> &numbers = b < part.lineNumbers.size() ? part.lineNumbers[b] : std::vector<int>{};
            std::size_t at = 0;
            bool firstOfBlock = true;
            for (auto &lines : splitLyricLines(section.blocks[b], linesPerSlide, fits)) {
                WordsSlide slide;
                slide.firstLine = at < numbers.size() ? numbers[at] : part.firstLine;
                at += lines.size();
                slide.lastLine = at > 0 && at - 1 < numbers.size() ? numbers[at - 1] : part.lastLine;
                slide.forced = b > 0 && firstOfBlock;
                slide.lines = std::move(lines);
                firstOfBlock = false;
                slides.push_back(std::move(slide));
            }
        }
    }

    // In play order.
    for (std::size_t p = 0; p < out.trace.parts.size(); ++p) {
        const TextPart &part = out.trace.parts[p];
        if (part.kind == TextPart::Kind::Missing || part.section < 0)
            continue;
        const auto &slides = out.slides[std::size_t(part.section)];
        if (!slides.empty())
            out.firstPlayed[p] = int(out.played.size());
        for (std::size_t k = 0; k < slides.size(); ++k)
            out.played.push_back({int(p), part.section, int(k)});
    }
    return out;
}

} // namespace lumen::core::songs
