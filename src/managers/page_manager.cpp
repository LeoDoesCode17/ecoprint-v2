#include "page_manager.h"
#include "sensor_manager.h"
#include "state_manager.h"
#include "ota_manager.h"
#include "pages/i_page.h"
#include "pages/menu_page.h"
#include "pages/page1.h"
#include "pages/page2.h"
#include "pages/page3.h"
#include "pages/test_actuator_page.h"
#include "pages/modify_servo_page.h"
#include "pages/collect_data_page.h"
#include "pages/sensor_dashboard_page.h"
#include "pages/setting_page.h"
#include "pages/sensor_calibration_page.h"
#include "pages/process_calibration_page.h"
#include "pages/thermocouple_calibration_page.h"
#include "pages/hysteresis_calibration_page.h"
#include "pages/steaming_summary_page.h"
#include "pages/test_sensor_list_page.h"
#include "pages/test_thermocouple_page.h"
#include "pages/test_sht_page.h"
#include "pages/test_ir_flame_page.h"
#include "pages/test_float_switch_page.h"
#include "pages/landing_page.h"
#include "pages/network_configuration_page.h"
#include "pages/wifi_configuration_page.h"
#include "pages/mqtt_configuration_page.h"
#include "pages/network_status_page.h"
#include "pages/restart_confirmation_page.h"
#include "pages/ota_page.h"

namespace
{
    TFT_eSPI *tftPtr = nullptr;
    pages::IPage *currentPage = nullptr;
    pages::PageId currentPageId = pages::PageId::Menu; // NEW
    StateMachine lastState = StateMachine::IDLE;       // NEW

    // The page that was active before the current one, for navigateBack()
    pages::PageId previousPageId = pages::PageId::Landing;

    // Last OTA state seen, so the OTA page is opened once per change
    ota_manager::OtaState lastOtaState = ota_manager::OtaState::IDLE;
    long lastEncoderPosition = 0;

    int _temperature_celcius = 0, _timer_minutes = 0;

    bool pageForState(StateMachine state, pages::PageId &out)
    {
        switch (state)
        {
        case StateMachine::PREPARATION:
        case StateMachine::FILLING_WATER:
        case StateMachine::FIRING:
        case StateMachine::HEATING:
        case StateMachine::STEAMING:
            out = pages::PageId::SensorDashboard;
            return true;

        case StateMachine::COMPLETED:
        case StateMachine::FAILED:
        case StateMachine::ERROR:
            out = pages::PageId::SteamingSummaryPage;
            return true;

        case StateMachine::IDLE:
        default:
            return false; // leave the user wherever they are
        }
    }

    // The one place that maps a PageId to its concrete page object.
    // Adding a new page = one new case here + one new PageId enum value.
    pages::IPage *pageFor(pages::PageId id)
    {
        switch (id)
        {
        case pages::PageId::Menu:
            return &pages::menuPage;
        case pages::PageId::Page1:
            return &pages::page1;
        case pages::PageId::Page2:
            return &pages::page2;
        case pages::PageId::Page3:
            return &pages::page3;
        case pages::PageId::TestActuator:
            return &pages::test_actuator_page;
        case pages::PageId::ModifyServo:
            return &pages::modify_servo_page;
        case pages::PageId::CollectData:
            return &pages::collect_data_page;
        case pages::PageId::SensorDashboard:
            return &pages::sensor_dashboard_page;
        case pages::PageId::Setting:
            return &pages::settingPage;
        case pages::PageId::SensorCalibration:
            return &pages::sensorCalibrationPage;
        case pages::PageId::ProcessCalibration:
            return &pages::processCalibrationPage;
        case pages::PageId::ThermocoupleCalibration:
            return &pages::thermocoupleCalibrationPage;
        case pages::PageId::HysteresisCalibration:
            return &pages::hysteresisCalibrationPage;
        case pages::PageId::SteamingSummaryPage:
            return &pages::steaming_summary_page;
        case pages::PageId::TestSensorList:
            return &pages::test_sensor_list_page;
        case pages::PageId::TestThermocouple:
            return &pages::test_thermocouple_page;
        case pages::PageId::TestSht:
            return &pages::test_sht_page;
        case pages::PageId::TestIrFlame:
            return &pages::test_ir_flame_page;
        case pages::PageId::TestFloatSwitch:
            return &pages::test_float_switch_page;
        case pages::PageId::Landing:
            return &pages::landing_page;
        case pages::PageId::NetworkConfiguration:
            return &pages::networkConfigurationPage;
        case pages::PageId::WifiConfiguration:
            return &pages::wifiConfigurationPage;
        case pages::PageId::MqttConfiguration:
            return &pages::mqttConfigurationPage;
        case pages::PageId::NetworkStatus:
            return &pages::networkStatusPage;
        case pages::PageId::RestartConfirmation:
            return &pages::restartConfirmationPage;
        case pages::PageId::Ota:
            return &pages::otaPage;
        }
        return &pages::landing_page;
    }
}

namespace page_manager
{
    void initialize(TFT_eSPI &tft)
    {
        // pointer to global single tft
        tftPtr = &tft;
        lastState = state_manager::get_state_machine();
        lastOtaState = ota_manager::get_ota_state();

        // Navigate to page by id
        navigateTo(pages::PageId::Landing);
    }

    void update()
    {
        if (currentPage == nullptr || tftPtr == nullptr)
        {
            return;
        }

        // An OTA update started (or failed right away, e.g. wrong password):
        // show the OTA page. The OTA page returns to the previous page by
        // itself when the update fails.
        const ota_manager::OtaState otaState = ota_manager::get_ota_state();
        if (otaState != lastOtaState)
        {
            lastOtaState = otaState;
            const bool isStartOrFailure = (otaState == ota_manager::OtaState::IN_PROGRESS ||
                                           otaState == ota_manager::OtaState::FAILED);
            if (isStartOrFailure && currentPageId != pages::PageId::Ota)
            {
                navigateTo(pages::PageId::Ota);
                return;
            }
        }

        // The state machine may move the display to another page, but not
        // while the OTA page is open. lastState is left alone meanwhile, so a
        // state change that happened during the update is still picked up
        // once the OTA page has returned.
        if (currentPageId != pages::PageId::Ota)
        {
            StateMachine state = state_manager::get_state_machine();
            if (state != lastState)
            {
                lastState = state;
                pages::PageId target;
                bool is_correct_page = pageForState(state, target);
                if (is_correct_page && target != currentPageId)
                {
                    navigateTo(target);
                    return;
                }
            }
        }

        long position = sensor_manager::getEncoderPosition();
        long delta = position - lastEncoderPosition;
        lastEncoderPosition = position;
        bool buttonPressed = sensor_manager::wasEncoderButtonPressed();

        currentPage->update(*tftPtr, delta, buttonPressed);
    }

    void navigateTo(pages::PageId id)
    {
        if (currentPage != nullptr)
        {
            // Clean up states/variables from current page before navigating
            currentPage->onExit();
            previousPageId = currentPageId;
        }

        // Zero the underlying encoder count so the incoming page always
        // starts from a clean reference frame, regardless of how far the
        // encoder was turned on the previous page.
        sensor_manager::setEncoderPosition(0);
        lastEncoderPosition = 0;

        currentPageId = id;
        currentPage = pageFor(id);
        currentPage->onEnter(*tftPtr);
    }

    void navigateBack()
    {
        navigateTo(previousPageId);
    }

    int get_temperature_celcius()
    {
        return _temperature_celcius;
    }
    int get_timer_minutes()
    {
        return _timer_minutes;
    }
    void set_temperature_celcius(int value)
    {
        _temperature_celcius = value;
    }
    void set_timer_minutes(int value)
    {
        _timer_minutes = value;
    }
}