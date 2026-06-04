#include "AudioProcessor.h"
#include "smbPitchShift.h"

#include <iostream>

std::atomic<bool> running = true;

AudioProcessor::AudioProcessor() {}

AudioProcessor::~AudioProcessor() {}

// reads from the audio input stream and writes to the ring buffer
void AudioProcessor::readAudio(float *inputBuffer, int bufferSize)
{
    PaError err = Pa_ReadStream(stream, inputBuffer, bufferSize);
    checkErr(err);

    ringBufferWrite(inputBuffer, bufferSize);
}

// reads from the ring buffer, processes the audio data, and writes to the audio output stream
void AudioProcessor::processAudio(float *outputBuffer, int bufferSize)
{
    float tempInputBuffer[BUFFER_SIZE];

    ringBufferRead(tempInputBuffer, bufferSize);

    if (processorMode == PASSTHROUGH)
    {
        passthrough(tempInputBuffer, outputBuffer, bufferSize);
    }
    else if (processorMode == PITCHSHIFT)
    {
        pitchShift(tempInputBuffer, outputBuffer, bufferSize);
    }

    PaError err = Pa_WriteStream(stream, outputBuffer, bufferSize);
    checkErr(err);
}

// handles Pa_Initialize, Pa_OpenDefaultStream, Pa_StartStream
void AudioProcessor::start()
{
    PaError err = Pa_Initialize();
    checkErr(err);

    int defaultInputDevice = Pa_GetDefaultInputDevice();
    int defaultOutputDevice = Pa_GetDefaultOutputDevice();

    if (defaultInputDevice == paNoDevice || defaultOutputDevice == paNoDevice)
    {
        std::cerr << "No default input or output device found." << std::endl;
        Pa_Terminate();
        exit(-1);
    }

    err = Pa_OpenDefaultStream(&stream,
                               INPUT_CHANNEL_NO,
                               OUTPUT_CHANNEL_NO,
                               SAMPLE_FORMAT,
                               SAMPLING_FREQ,
                               BUFFER_SIZE,
                               nullptr,
                               nullptr);
    checkErr(err);

    err = Pa_StartStream(stream);
    checkErr(err);

    std::cout << "Audio processor running..." << std::endl;
    std::cout << std::endl;

    std::cout << "Hotkeys:" << std::endl;
    std::cout << "  's' - Enable pitch shifting" << std::endl;
    std::cout << "  'p' - Passthrough mode" << std::endl;
    std::cout << "  'u' - Pitch up (+0.5)" << std::endl;
    std::cout << "  'd' - Pitch down (-0.5)" << std::endl;
    std::cout << "  'q' - Quit" << std::endl;

    std::cout << std::endl;
    std::cout << "Current mode: Passthrough" << std::endl;
}

// handles Pa_StopStream, Pa_CloseStream, Pa_Terminate
void AudioProcessor::stop()
{
    PaError err = Pa_StopStream(stream);
    checkErr(err);

    err = Pa_CloseStream(stream);
    checkErr(err);

    Pa_Terminate();
}

void AudioProcessor::adjustPitchShiftFactor(double incrementFactor)
{
    double newFactor = pitchShiftFactor.load() + incrementFactor;

    if (newFactor < 0.5)
        newFactor = 0.5;

    if (newFactor > 2.0)
        newFactor = 2.0;

    pitchShiftFactor.store(newFactor);
}

void AudioProcessor::resetPitchShiftFactor()
{
    pitchShiftFactor.store(1.0);
}

// to prevent deadlocks in the case where the user tries to quit while the processing thread is waiting on the condition variable, we need to notify all waiting threads to wake up and check the running flag
void AudioProcessor::checkRunning()
{
    if (!running.load())
    {
        cvRbNotEmpty.notify_all();
        cvRbNotFull.notify_all();
    }
}

// setters and getters
void AudioProcessor::setMode(Mode mode)
{
    processorMode.store(mode);
}

Mode AudioProcessor::getMode()
{
    return processorMode.load();
}

double AudioProcessor::getPitchShiftFactor()
{
    return pitchShiftFactor.load();
}

// passthrough mode used in processAudio
void AudioProcessor::passthrough(float *inputBuffer, float *outputBuffer, int bufferSize)
{
    for (int i = 0; i < bufferSize; ++i)
    {
        outputBuffer[i] = inputBuffer[i];
    }
}

// pitchShift mode used in processAudio
void AudioProcessor::pitchShift(float *inputBuffer, float *outputBuffer, int bufferSize)
{
    smbPitchShift(
        pitchShiftFactor,
        bufferSize,
        FFT_FRAME_SIZE,
        OSAMP,
        SAMPLING_FREQ,
        inputBuffer,
        outputBuffer);
}

void AudioProcessor::ringBufferWrite(float *inputBuffer, int bufferSize)
{
    ringBufferMutex.lock();

    cvRbNotFull.wait(ringBufferMutex, [&]()
                     { return ((ringBufferWriteIndex - ringBufferReadIndex) <= RING_BUFFER_SIZE - bufferSize) || !running.load(); });

    if (!running.load())
    {
        ringBufferMutex.unlock();
        return;
    }

    for (int i = 0; i < bufferSize; ++i)
    {
        ringBuffer[ringBufferWriteIndex % RING_BUFFER_SIZE] = inputBuffer[i];
        ringBufferWriteIndex++;
    }

    cvRbNotEmpty.notify_all();

    ringBufferMutex.unlock();
}

void AudioProcessor::ringBufferRead(float *outputBuffer, int bufferSize)
{
    ringBufferMutex.lock();

    cvRbNotEmpty.wait(ringBufferMutex, [&]()
                      { return ((ringBufferWriteIndex - ringBufferReadIndex) >= bufferSize) || !running.load(); });

    if (!running.load())
    {
        ringBufferMutex.unlock();
        return;
    }

    for (int i = 0; i < bufferSize; ++i)
    {
        outputBuffer[i] = ringBuffer[ringBufferReadIndex % RING_BUFFER_SIZE];
        ringBufferReadIndex++;
    }

    cvRbNotFull.notify_all();

    ringBufferMutex.unlock();
}

void AudioProcessor::checkErr(PaError err)
{
    if (err == paInputOverflowed || err == paOutputUnderflowed)
        return;

    if (err != paNoError)
    {
        printf("PortAudio error: %s\n", Pa_GetErrorText(err));
        exit(EXIT_FAILURE);
    }
}

void processUserInput(char key, AudioProcessor *processor)
{
    switch (key)
    {
    case QUIT:
        running = false;
        processor->checkRunning();
        std::cout << "Quitting the program..." << std::endl;
        break;

    case PITCH_SHIFT_UP:

        if (processor->getMode() == PITCHSHIFT)
        {
            if (processor->getPitchShiftFactor() < 2.0)
            {
                processor->adjustPitchShiftFactor(0.5);

                std::cout << "Pitch shift factor increased to "
                          << processor->getPitchShiftFactor()
                          << std::endl;
            }
            else
            {
                std::cout << "Pitch shift factor is already at maximum value of 2.0" << std::endl;
            }
        }
        else
        {
            std::cout << "Pitch shift mode is not active" << std::endl;
        }

        break;

    case PITCH_SHIFT_DOWN:

        if (processor->getMode() == PITCHSHIFT)
        {
            if (processor->getPitchShiftFactor() > 0.5)
            {
                processor->adjustPitchShiftFactor(-0.5);

                std::cout << "Pitch shift factor decreased to "
                          << processor->getPitchShiftFactor()
                          << std::endl;
            }
            else
            {
                std::cout << "Pitch shift factor is already at minimum value of 0.5" << std::endl;
            }
        }
        else
        {
            std::cout << "Pitch shift mode is not active" << std::endl;
        }

        break;

    case SELECT_PITCH_SHIFT:

        if (processor->getMode() != PITCHSHIFT)
        {
            processor->setMode(PITCHSHIFT);

            processor->resetPitchShiftFactor(); // reset pitch shift factor to default 1.0
            std::cout << "Switched to pitch shift mode" << std::endl;
        }
        else
        {
            std::cout << "Already in pitch shift mode" << std::endl;
        }

        break;

    case SELECT_PASSTHROUGH:

        if (processor->getMode() != PASSTHROUGH)
        {
            processor->setMode(PASSTHROUGH);

            std::cout << "Switched to passthrough mode" << std::endl;
        }
        else
        {
            std::cout << "Already in passthrough mode" << std::endl;
        }

        break;

    default:
        break;
    }
}
