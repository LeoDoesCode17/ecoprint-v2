#include "ota_page.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include "managers/page_manager.h"
#include "theme.h"

namespace pages
{
    OtaPage otaPage;
    namespace t = theme;
    using ota_manager::OtaState;

    namespace
    {
        // Layout (designed for 480x320) - same header as the other pages
        constexpr int kTitleY = 34;
        constexpr int kDividerY = 58;

        // Status pill under the title
        constexpr int kStatusY = 100; // vertical center
        constexpr int kStatusW = 240;
        constexpr int kStatusH = 30;

        // Big percentage, progress bar and message
        constexpr int kPercentY = 160;
        constexpr int kBarX = 40;
        constexpr int kBarY = 204;
        constexpr int kBarW = 400;
        constexpr int kBarH = 28;
        constexpr int kBarInset = 3; // gap between the bar frame and its fill
        constexpr int kMessageY = 264;

        // How long "FAILED" stays on screen before going back
        constexpr unsigned long kFailedShowMs = 3000;

        // Same green as the other pages' "active" color
        constexpr uint16_t kOk = t::rgb(110, 200, 100);

        const char *statusLabel(OtaState state, uint8_t progress)
        {
            switch (state)
            {
            case OtaState::IN_PROGRESS:
                // The update has started but no data has been counted yet
                return (progress == 0) ? "STARTING" : "UPLOADING";
            case OtaState::SUCCESS:
                return "COMPLETE";
            case OtaState::FAILED:
                return "FAILED";
            case OtaState::IDLE:
            default:
                return "WAITING";
            }
        }

        uint16_t barColor(OtaState state)
        {
            switch (state)
            {
            case OtaState::SUCCESS:
                return kOk;
            case OtaState::FAILED:
                return t::kTerracotta;
            default:
                return t::kOchre;
            }
        }
    }

    void OtaPage::onEnter(TFT_eSPI &tft)
    {
        const int cx = tft.width() / 2;

        _shown_state = -1;
        _shown_progress = -1;
        _shown_label = "";
        _state_since_ms = millis();

        tft.fillScreen(t::kBg);

        // Title + divider (same style as the other pages)
        tft.setTextDatum(MC_DATUM);
        tft.setTextFont(4);
        tft.setTextSize(1);
        tft.setTextColor(t::kCream, t::kBg);
        tft.drawString("Firmware Update", cx, kTitleY);

        tft.drawFastHLine(cx - 70, kDividerY, 60, t::kSage);
        tft.drawFastHLine(cx + 10, kDividerY, 60, t::kSage);
        tft.fillCircle(cx, kDividerY, 3, t::kOchre);

        // Draw the current state right away
        refresh(tft);
    }

    void OtaPage::onExit()
    {
    }

    void OtaPage::update(TFT_eSPI &tft, long encoderDelta, bool buttonPressed)
    {
        // Nothing to scroll or select while an update runs
        (void)encoderDelta;
        (void)buttonPressed;

        refresh(tft);
    }

    void OtaPage::refresh(TFT_eSPI &tft)
    {
        const OtaState state = ota_manager::get_ota_state();
        uint8_t progress = ota_manager::get_ota_progress();
        if (progress > 100)
        {
            progress = 100;
        }

        // No update is running (the state was reset): nothing to show here
        if (state == OtaState::IDLE)
        {
            page_manager::navigateBack();
            return;
        }

        const bool stateChanged = (static_cast<int>(state) != _shown_state);
        if (stateChanged)
        {
            _shown_state = static_cast<int>(state);
            _state_since_ms = millis();
        }

        // Status pill and message: when the state or its label changes
        const char *label = statusLabel(state, progress);
        if (stateChanged || strcmp(label, _shown_label) != 0)
        {
            _shown_label = label;
            drawStatus(tft, state, label);
            if (stateChanged)
            {
                drawMessage(tft, state);
            }
        }

        // Percentage and bar: when the progress (or the bar color) changes
        if (stateChanged || static_cast<int>(progress) != _shown_progress)
        {
            // The bar only moves forward, so normally just the new part is
            // painted; a state change or a restart redraws all of it.
            const bool full = stateChanged || static_cast<int>(progress) < _shown_progress;
            drawPercent(tft, progress);
            drawBar(tft, progress, state, full);
            _shown_progress = progress;
        }

        // A failed update is shown for a moment, then we go back to the page
        // that was open before the update started
        if (state == OtaState::FAILED && millis() - _state_since_ms >= kFailedShowMs)
        {
            page_manager::navigateBack();
        }
    }

    void OtaPage::drawStatus(TFT_eSPI &tft, OtaState state, const char *label)
    {
        uint16_t fill = t::kCardIdle;
        uint16_t border = t::kLeafDark;
        uint16_t text = t::kSage;

        switch (state)
        {
        case OtaState::IN_PROGRESS:
            fill = t::kOchre;
            border = t::kOchre;
            text = t::kBg;
            break;
        case OtaState::SUCCESS:
            fill = kOk;
            border = kOk;
            text = t::kBg;
            break;
        case OtaState::FAILED:
            fill = t::kBack;
            border = t::kTerracotta;
            text = t::kCream;
            break;
        default: // neutral
            break;
        }

        // The pill always covers the same rectangle, so a redraw fully
        // replaces the previous state - no clearing needed.
        const int cx = tft.width() / 2;
        const int x = cx - kStatusW / 2;
        const int y = kStatusY - kStatusH / 2;

        tft.fillRoundRect(x, y, kStatusW, kStatusH, kStatusH / 2, fill);
        tft.drawRoundRect(x, y, kStatusW, kStatusH, kStatusH / 2, border);

        tft.setTextDatum(MC_DATUM);
        tft.setTextSize(1);
        tft.setTextFont(4);
        tft.setTextColor(text, fill);
        tft.drawString(label, cx, kStatusY);
    }

    void OtaPage::drawMessage(TFT_eSPI &tft, OtaState state)
    {
        const char *message = "";
        uint16_t color = t::kSage;

        switch (state)
        {
        case OtaState::IN_PROGRESS:
            message = "Do not turn off the device";
            color = t::kOchre;
            break;
        case OtaState::SUCCESS:
            message = "Update complete. Rebooting...";
            color = kOk;
            break;
        case OtaState::FAILED:
            message = "Update failed. Returning to the previous page...";
            color = t::kTerracotta;
            break;
        default:
            break;
        }

        // The messages have different lengths, so clear the line first
        tft.fillRect(0, kMessageY - 10, tft.width(), 20, t::kBg);

        tft.setTextDatum(MC_DATUM);
        tft.setTextFont(2);
        tft.setTextSize(1);
        tft.setTextColor(color, t::kBg);
        tft.drawString(message, tft.width() / 2, kMessageY);
    }

    void OtaPage::drawPercent(TFT_eSPI &tft, uint8_t progress)
    {
        char text[8];
        snprintf(text, sizeof(text), "%u%%", static_cast<unsigned>(progress));

        tft.setTextDatum(MC_DATUM);
        tft.setTextFont(4);
        tft.setTextSize(2);
        tft.setTextColor(t::kCream, t::kBg);

        // The text padding paints over the previous text, so no flicker
        tft.setTextPadding(160);
        tft.drawString(text, tft.width() / 2, kPercentY);
        tft.setTextPadding(0);
        tft.setTextSize(1);
    }

    void OtaPage::drawBar(TFT_eSPI &tft, uint8_t progress, OtaState state, bool full)
    {
        const int innerX = kBarX + kBarInset;
        const int innerY = kBarY + kBarInset;
        const int innerW = kBarW - 2 * kBarInset;
        const int innerH = kBarH - 2 * kBarInset;
        const int fillW = innerW * progress / 100;
        const uint16_t color = barColor(state);

        if (full)
        {
            tft.fillRoundRect(kBarX, kBarY, kBarW, kBarH, 8, t::kCardIdle);
            tft.drawRoundRect(kBarX, kBarY, kBarW, kBarH, 8, t::kLeafDark);
            if (fillW > 0)
            {
                tft.fillRect(innerX, innerY, fillW, innerH, color);
            }
        }
        else
        {
            // Paint only the part that was added since the last draw
            const int previousW = innerW * _shown_progress / 100;
            if (fillW > previousW)
            {
                tft.fillRect(innerX + previousW, innerY, fillW - previousW, innerH, color);
            }
        }
    }
}