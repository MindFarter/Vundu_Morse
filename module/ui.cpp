// Styled after MeshtasticUI: dark, Meshtastic green, icon tabs (along the top here) and chat bubbles.
#include "ui.h"

#include <OLEDDisplayFonts.h>

#include <algorithm>

#include "graphics/TFTColorRegions.h"
#include "morse.h"
#include "version.h"

namespace {
constexpr int kW = 240, kH = 135;
constexpr int kTabH = 22, kTop = 24, kLineH = 12, kStatusY = 121;  // body is between the tabs and the status bar
constexpr int kBodyH = kStatusY - kTop;
constexpr int kListRows = 6;
constexpr int kMorseCols = 6, kMorseRows = 5, kCellW = 39, kCellH = 19;

// RGB565
constexpr uint16_t kBg = 0x0000, kPanel = 0x2124, kText = 0xFFFF, kDim = 0x9CF3, kGreen = 0x674F, kAmber = 0xFE60,
                   kRed = 0xFB0C;

// 8x8 tab icons, one bit per pixel, left pixel in the lowest bit.
const uint8_t kIcons[kViews][8] = {
    {0x80, 0x40, 0x20, 0x10, 0x08, 0x05, 0x03, 0xFF}, // Compose: pencil
    {0x00, 0xDB, 0xDB, 0x00, 0x00, 0x5F, 0x5F, 0x00}, // Morse: dots and dashes
    {0x7E, 0x81, 0x81, 0x81, 0x81, 0x7E, 0x0C, 0x04}, // Chat: speech bubble
    {0x18, 0x3C, 0x3C, 0x18, 0x00, 0x7E, 0xFF, 0xFF}, // Contacts: person
    {0x3C, 0x42, 0x99, 0xA5, 0x99, 0x42, 0x3C, 0x00}, // Nearby: radio rings
};

struct Painter {
    OLEDDisplay* d;
    int16_t x, y;
    void text(int left, int top, const std::string& s) const { d->drawString(x + left, y + top, s.c_str()); }
    void box(int left, int top, int w, int h) const { d->fillRect(x + left, y + top, w, h); }
    void outline(int left, int top, int w, int h) const { d->drawRect(x + left, y + top, w, h); }
    int width(const std::string& s) const { return d->getStringWidth(s.c_str()); }
    // Colours one rectangle of this otherwise one-bit screen.
    void color(int left, int top, int w, int h, uint16_t on, uint16_t off = kBg) const {
        graphics::registerTFTColorRegionDirect(x + left, y + top, w, h, on, off);
    }
};

// Break text into lines no wider than given.
std::vector<std::string> wrap(const Painter& p, const std::string& text, int width) {
    std::vector<std::string> lines(1);
    for (char c : text) {
        lines.back() += c;
        if (p.width(lines.back()) <= width) continue;
        // Break at the last space, or mid-word if the word fills the whole line.
        const size_t space = lines.back().find_last_of(' ');
        const size_t cut   = space == std::string::npos || space == 0 ? lines.back().size() - 1 : space + 1;
        const std::string rest = lines.back().substr(cut);
        lines.back().resize(cut);
        lines.push_back(rest);
    }
    return lines;
}

void drawTabs(const Painter& p, const AppState& s) {
    static const char* const kNames[kViews] = {"Compose", "Morse", "Chat", "Contacts", "Nearby"};
    constexpr int kTabW = kW / kViews;
    p.color(0, 0, kW, kTabH, kDim, kPanel);
    for (int i = 0; i < kViews; i++) {
        const int left = i * kTabW;
        if (i == static_cast<int>(s.view)) p.color(left, 0, kTabW, kTabH, kGreen, kPanel);
        p.d->drawXbm(p.x + left + (kTabW - 8) / 2, p.y + 2, 8, 8, kIcons[i]);
        p.text(left + (kTabW - p.width(kNames[i])) / 2, 9, kNames[i]);
        if (i == static_cast<int>(s.view)) p.box(left + 4, kTabH - 2, kTabW - 8, 2);
    }
}

void drawCompose(const Painter& p, const AppState& s) {
    const std::string to = s.target < 0 ? "No one chosen" : "To " + s.contacts->label(s.target);
    p.color(0, kTop, kW, kLineH + 1, kGreen);
    p.text(4, kTop, to);
    const std::string count = std::to_string(s.draft.size()) + "/" + std::to_string(kMaxText);
    p.text(kW - 4 - p.width(count), kTop, count);

    p.outline(1, kTop + 15, kW - 2, kBodyH - 17);
    const auto lines  = wrap(p, s.draft + "_", kW - 14);
    const size_t skip = lines.size() > 6 ? lines.size() - 6 : 0;
    for (size_t i = skip; i < lines.size(); i++) p.text(6, kTop + 18 + (i - skip) * kLineH, lines[i]);
}

// Each hex character with its Morse underneath, drawn as shapes so dots and dashes stay clear.
void drawMorse(const Painter& p, const AppState& s) {
    if (s.hex.empty()) return p.text(4, kTop + 4, "Nothing sent or received yet.");
    const size_t tagStart = s.hex.size() - std::min(s.hex.size(), kTagLen * 2);
    const size_t first    = s.scroll * kMorseCols;
    for (size_t i = first; i < std::min(s.hex.size(), first + kMorseCols * kMorseRows); i++) {
        int left      = 3 + (i - first) % kMorseCols * kCellW;
        const int top = kTop + (i - first) / kMorseCols * kCellH;
        // Amber marks the authentication tag: one region per row, as the screen only has room for a few.
        if (i >= tagStart && (i == tagStart || (i - first) % kMorseCols == 0)) {
            p.color(left, top, (kMorseCols - (i - first) % kMorseCols) * kCellW, kCellH, kAmber);
        }
        p.text(left, top, s.hex.substr(i, 1));
        for (const char* m = morseFor(s.hex[i]); *m; m++) {
            const int w = *m == '-' ? 5 : 2;
            p.box(left, top + 13, w, 3);
            left += w + 2;
        }
    }
}

// One bubble per message: received on the left, ours on the right.
void drawChat(const Painter& p, const AppState& s) {
    if (s.inbox.empty()) return p.text(4, kTop + 4, "No messages yet.");
    constexpr int kBubbleW = 208;
    int top = kTop;
    for (size_t i = s.scroll; i < s.inbox.size(); i++) {
        const InboxItem& m = s.inbox[i];
        const auto lines   = wrap(p, m.text, kBubbleW - 10);
        const int h        = (lines.size() + 2) * kLineH + 5;
        if (top + h > kStatusY && i != static_cast<size_t>(s.scroll)) break;
        const int left       = m.mine ? kW - kBubbleW - 3 : 2;
        const uint16_t color = m.old ? kRed : m.mine ? kDim : kGreen;
        p.color(left, top, kBubbleW, std::min(h, kStatusY - top), color);
        p.color(left + 3, top + 2 * kLineH + 2, kBubbleW - 6, std::max(0, std::min<int>(lines.size() * kLineH, kStatusY - top - 2 * kLineH - 2)),
                kText);
        p.outline(left, top, kBubbleW, std::min(h, kStatusY - top));
        std::string head = (m.mine ? "To " : "") + m.from + "  #" + std::to_string(m.seq);
        if (!m.mine) head += "  " + std::to_string(m.rssi) + " dBm";
        p.text(left + 5, top + 1, head);
        p.text(left + 5, top + 1 + kLineH, fixText(m.fix) + (m.old ? "  TIME OFF" : ""));
        for (size_t l = 0; l < lines.size() && top + 2 + (l + 3) * kLineH <= kStatusY; l++) {
            p.text(left + 5, top + 2 + (l + 2) * kLineH, lines[l]);
        }
        top += h + 3;
    }
}

void drawList(const Painter& p, const AppState& s, const std::vector<std::string>& rows, int top, int shown) {
    const int first = std::max(0, s.cursor - shown + 1);
    for (int i = first; i < static_cast<int>(rows.size()) && i < first + shown; i++) {
        const int at = top + (i - first) * (kLineH + 2);
        if (i == s.cursor) {
            p.color(1, at, kW - 2, kLineH + 1, kBg, kGreen);
        } else {
            p.color(1, at, kW - 2, kLineH + 1, kText, kPanel);
        }
        p.text(5, at, rows[i]);
    }
}

void drawPeople(const Painter& p, const AppState& s) {
    std::vector<std::string> rows;
    for (int i = 0; i < s.contacts->count; i++) {
        const std::string name = s.naming && i == s.cursor ? "Name: " + s.name + "_" : s.contacts->label(i);
        rows.push_back((i == s.target ? "* " : "   ") + name + "   (" + unitName(s.contacts->node(i)) + ")");
    }
    drawList(p, s, rows, kTop, kListRows);
    if (rows.empty()) p.text(4, kTop + 4, "No contacts yet. Add them in Nearby.");
    p.color(0, kStatusY - 13, kW, 12, kDim);
    p.text(3, kStatusY - 13, s.naming ? "Enter: save   Tab: cancel" : "Enter: send to   N: name   D: remove");
}

void drawNearby(const Painter& p, const AppState& s) {
    if (!s.code.empty()) {
        p.text(4, kTop, "Adding " + unitName(s.nearby[s.cursor].node));
        p.text(4, kTop + 16, "Is this code the same on their screen?");
        p.color(20, kTop + 34, 200, 24, kGreen, kPanel);
        p.d->setFont(ArialMT_Plain_16);
        p.text((kW - p.width(s.code)) / 2, kTop + 37, s.code);
        p.d->setFont(ArialMT_Plain_10);
        p.text(4, kTop + 66, "Y: yes, save      N: no");
        return;
    }
    p.color(0, kTop, kW, kLineH, kGreen);
    p.text(3, kTop, "You are " + s.me + "     v" VUNDU_MORSE_VERSION);
    std::vector<std::string> rows;
    for (const Found& f : s.nearby) {
        rows.push_back(unitName(f.node) + "     " + std::to_string(f.rssi) + " dBm" +
                       (s.contacts->find(f.pub) >= 0 ? "     saved" : ""));
    }
    drawList(p, s, rows, kTop + 14, kListRows - 1);
    p.color(0, kStatusY - 13, kW, 12, kDim);
    p.text(3, kStatusY - 13, "S: scan   Enter: add to contacts");
}
}  // namespace

int maxScroll(const AppState& s) {
    int extra = 0;
    if (s.view == View::Morse) extra = (static_cast<int>(s.hex.size()) + kMorseCols - 1) / kMorseCols - kMorseRows;
    if (s.view == View::Inbox) extra = static_cast<int>(s.inbox.size()) - 1;  // one message at a time
    return std::max(0, extra);
}

void drawUi(OLEDDisplay* d, const AppState& s, int16_t x, int16_t y) {
    const Painter p{d, x, y};
    d->setTextAlignment(TEXT_ALIGN_LEFT);
    d->setFont(ArialMT_Plain_10);
    d->setColor(WHITE);
    p.color(0, 0, kW, kH, kText);
    drawTabs(p, s);
    switch (s.view) {
    case View::Compose:
        drawCompose(p, s);
        break;
    case View::Morse:
        drawMorse(p, s);
        break;
    case View::Inbox:
        drawChat(p, s);
        break;
    case View::People:
        drawPeople(p, s);
        break;
    case View::Nearby:
        drawNearby(p, s);
        break;
    }
    p.color(0, kStatusY, kW, kH - kStatusY, s.gnssFix ? kGreen : kDim, kPanel);
    const std::string gps = s.gnssFix ? "GPS" : "no GPS";
    p.text(kW - 4 - p.width(gps), kStatusY, gps);
    // Keep the status clear of the GPS label.
    std::string status = s.open ? s.status : "Enter: use Vundu Morse";
    while (p.width(status) > kW - 12 - p.width(gps)) status.pop_back();
    p.text(3, kStatusY, status);
}
