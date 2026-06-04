#pragma once

#include "portaudio.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>

enum Keys
{
    NONE = 0,
    QUIT = 'q',
    PITCH_SHIFT_UP = 'u',
    PITCH_SHIFT_DOWN = 'd',
    SELECT_PITCH_SHIFT = 's',
    SELECT_PASSTHROUGH = 'p'
};

enum Mode
{
    PASSTHROUGH,
    PITCHSHIFT
};

// Constants for device initialization and audio processing
const int SAMPLING_FREQ = 44100;
const int BUFFER_SIZE = 512;
const int OSAMP = 8;   // for pitch shifter
const int FFT_FRAME_SIZE = 1024; // for pitch shifter 
const int RING_BUFFER_SIZE = BUFFER_SIZE * 8; // Size of the ring buffer
const int INPUT_CHANNEL_NO = 1;
const int OUTPUT_CHANNEL_NO = 1;
const PaSampleFormat SAMPLE_FORMAT = paFloat32;
const bool PRINTDEFAULTDEVICEONLY = true;

extern std::atomic<bool> running;

// Base class for audio processing
class AudioProcessor
{
public:
    AudioProcessor();
    ~AudioProcessor();

    // reads from the audio input stream and writes to the ring buffer
    void readAudio(float *inputBuffer, int bufferSize);

    // reads from the ring buffer, processes the audio data, and writes to the audio output stream
    void processAudio(float *outputBuffer, int bufferSize);

    // handles Pa_Initialize, Pa_OpenDefaultStream, Pa_StartStream
    void start();

    // handles Pa_StopStream, Pa_CloseStream, Pa_Terminate
    void stop();

    void adjustPitchShiftFactor(double incrementFactor);

    void resetPitchShiftFactor();

    // to prevent deadlocks in the case where the user tries to quit while the processing thread is waiting on the condition variable, we need to notify all waiting threads to wake up and check the running flag
    void checkRunning();

    // setters and getters
    void setMode(Mode mode);

    Mode getMode();

    double getPitchShiftFactor();

private:
    PaStream *stream;

    // ring buffer for audio data
    float ringBuffer[RING_BUFFER_SIZE] = {0};
    int ringBufferWriteIndex = 0;
    int ringBufferReadIndex = 0;

    // thread safety variables
    std::mutex ringBufferMutex;

    // condition variables to signal when the ring buffer is not empty or not full
    std::condition_variable_any cvRbNotEmpty;
    std::condition_variable_any cvRbNotFull;

    // variables made atomic for thread safety
    std::atomic<Mode> processorMode = PASSTHROUGH;
    std::atomic<double> pitchShiftFactor = 1.0;

    // passthrough mode used in processAudio
    void passthrough(float *inputBuffer, float *outputBuffer, int bufferSize);

    // pitchShift mode used in processAudio
    void pitchShift(float *inputBuffer, float *outputBuffer, int bufferSize);

    void ringBufferWrite(float *inputBuffer, int bufferSize);

    void ringBufferRead(float *outputBuffer, int bufferSize);

    void checkErr(PaError err);
};

void processUserInput(char key, AudioProcessor *processor);
