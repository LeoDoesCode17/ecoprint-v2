#pragma once
#include "i_page.h"
#include "managers/ota_manager.h"

namespace pages
{
    // Shown while a firmware update (ArduinoOTA) is running. page_manager
    // opens it when an update starts; the page then follows ota_manager's
    // state:
    //
    //   IN_PROGRESS -> "STARTING", then "UPLOADING" with a progress bar
    //   SUCCESS     -> "COMPLETE" (the board reboots by itself)
    //   FAILED      -> "FAILED" for a few seconds, then back to the page that
    //                  was open right before the update started
    //
    // Input is ignored while an update runs. Only the main task draws: the
    // OTA callbacks just update ota_manager's state, this page polls it.
    class OtaPage : public IPage
    {
    public:
        void onEnter(TFT_eSPI &tft) override;
        void onExit() override;
        void update(TFT_eSPI &tft, long encoderDelta, bool buttonPressed) override;

    private:
        // Reads ota_manager and redraws whatever changed
        void refresh(TFT_eSPI &tft);

        void drawStatus(TFT_eSPI &tft, ota_manager::OtaState state, const char *label);
        void drawMessage(TFT_eSPI &tft, ota_manager::OtaState state);
        void drawPercent(TFT_eSPI &tft, uint8_t progress);
        void drawBar(TFT_eSPI &tft, uint8_t progress, ota_manager::OtaState state, bool full);

        // What is on screen right now (-1 / "" = nothing drawn yet), so each
        // part is only redrawn when it changes
        int _shown_state = -1;
        int _shown_progress = -1;
        const char *_shown_label = "";

        // When the current state was first seen (for the failure timeout)
        unsigned long _state_since_ms = 0;
    };

    extern OtaPage otaPage;
}