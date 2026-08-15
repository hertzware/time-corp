#ifndef VOICE_SERVICE_H
#define VOICE_SERVICE_H

#include <Arduino.h>

// Initialize codecs + i2s_std duplex capture (Waveshare ES8311/ES7210)
bool initVoiceRecording();

// Record audio, encode to Base64, POST to Google Cloud STT, return stock symbol or transcript
String recordAndTranscribe();

#endif // VOICE_SERVICE_H
