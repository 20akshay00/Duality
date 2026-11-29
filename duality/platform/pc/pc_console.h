// The PC host's stand-ins for the console's own hardware (platform.h): the microphone (the
// default recording device; holding M, or the resource monitor's Blow, is a blow), the battery
// (the computer's, or a level chosen in the monitor, to try a game's low-battery path) and the
// backlight (dims the window). The monitor reads and sets this. PC only.

#pragma once

struct PcConsole
{
    bool micActive = false;     // the game uses the microphone (platform::setMicActive)
    bool micOpen = false;       // a recording device answered
    int micLevel = 0;           // this frame's, fx12 raw (what the game sees)
    bool blowFromMonitor = false;
    int batteryOverride = -1;   // 0-15, or -1: the computer's
    bool chargingOverride = false;
    int backlight = 5;          // 0-5, as platform::setBacklight left it
};

PcConsole &pcConsole();

// This frame's microphone level (microphone.cpp), recording what it heard; `blowKey`: M held
// over the game's window.
int pollMicrophone(bool blowKey);
